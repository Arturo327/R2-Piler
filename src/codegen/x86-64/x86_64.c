#include "codegen/x86-64/common.h"
#include "codegen/dwarf.h"
#include <string.h>

static uint32_t find_main (IR *ir)
{
	for (uint32_t i = 0; i < ir->fn_count; i++)
		if (ir->fns[i].len == 4 && !strncmp(ir->fns[i].name, "main", 4)) return i;
	return NO_REG;
}

static void save_entry_args (CodeGen *c, int style, const char *init_sym)
{
	int one = style == MAIN_ARGC32 || style == MAIN_ARGC64;

	cg_printf(c, "\tpushq %%rdi\n\t.cfi_def_cfa_offset 16\n");
	if (one) {
		cg_printf(c, "\tcall %s\n", init_sym);
		cg_printf(c, "\tpopq %%rdi\n\t.cfi_def_cfa_offset 8\n");
		return;
	}
	cg_printf(c, "\tpushq %%rsi\n\t.cfi_def_cfa_offset 24\n");
	cg_printf(c, "\tsubq $8, %%rsp\n\t.cfi_def_cfa_offset 32\n");
	cg_printf(c, "\tcall %s\n", init_sym);
	cg_printf(c, "\taddq $8, %%rsp\n\t.cfi_def_cfa_offset 24\n");
	cg_printf(c, "\tpopq %%rsi\n\t.cfi_def_cfa_offset 16\n");
	cg_printf(c, "\tpopq %%rdi\n\t.cfi_def_cfa_offset 8\n");
}

static void reshape_entry_args (CodeGen *c, int style)
{
	if (style == MAIN_ARGC64 || style == MAIN_ARGV64)
		cg_printf(c, "\tmovl %%edi, %%edi\n");
	else if (style == MAIN_SLICE) {
		cg_printf(c, "\tmovq %%rdi, %%rax\n");
		cg_printf(c, "\tmovq %%rsi, %%rdi\n");
		cg_printf(c, "\tmovl %%eax, %%esi\n");
	}
}

static void make_entry (CodeGen *c, int run_init)
{
	IR *ir = c->ir;
	uint32_t main_fn = find_main(ir);
	int style = ir->main_style;
	const char *init_sym = ir->fns[ir->init_fn].sym;

	if (main_fn == NO_REG) return;
	cg_printf(c, "\t.globl main\nmain:\n\t.cfi_startproc\n");
	cg_printf(c, "\t.cfi_def_cfa %%rsp, 8\n");
	if (run_init && style == MAIN_NONE) {
		cg_printf(c, "\tsubq $8, %%rsp\n\t.cfi_def_cfa_offset 16\n");
		cg_printf(c, "\tcall %s\n", init_sym);
		cg_printf(c, "\taddq $8, %%rsp\n\t.cfi_def_cfa_offset 8\n");
	} else if (run_init) save_entry_args(c, style, init_sym);
	reshape_entry_args(c, style);
	if (ir->destroy_all_fn != NO_REG) {
		cg_printf(c, "\tsubq $8, %%rsp\n\t.cfi_def_cfa_offset 16\n");
		cg_printf(c, "\tleaq %s(%%rip), %%rdi\n", ir->fns[ir->destroy_all_fn].sym);
		cg_printf(c, "\tcall atexit\n");
		cg_printf(c, "\taddq $8, %%rsp\n\t.cfi_def_cfa_offset 8\n");
	}
	if (ir->destroy_fn == NO_REG) {
		cg_printf(c, "\tjmp %s\n\t.cfi_endproc\n", ir->fns[main_fn].sym);
		return;
	}
	cg_printf(c, "\tsubq $8, %%rsp\n\t.cfi_def_cfa_offset 16\n");
	cg_printf(c, "\tcall %s\n", ir->fns[main_fn].sym);
	cg_printf(c, "\taddq $8, %%rsp\n\t.cfi_def_cfa_offset 8\n");
	cg_printf(c, "\tpushq %%rax\n\t.cfi_def_cfa_offset 16\n");
	cg_printf(c, "\tcall %s\n", ir->fns[ir->destroy_all_fn != NO_REG
			? ir->destroy_all_fn : ir->destroy_fn].sym);
	cg_printf(c, "\tpopq %%rax\n\t.cfi_def_cfa_offset 8\n");
	cg_printf(c, "\tret\n\t.cfi_endproc\n");
}

static void gen_fn (X86Fn *f, uint32_t i, uint8_t *state, int init_empty)
{
	IR *ir = f->cg->ir;
	IRFn *fn = ir->fns + i;

	if (state[i]) return;
	if (fn->is_extern || (init_empty && i == ir->init_fn)) {
		state[i] = 2;
		return;
	}
	state[i] = 1;
	for (uint32_t k = 0; k < fn->count; k++) {
		IRInstr *in = ir->instrs + fn->start + k;
		if (in->op == IR_CALL) gen_fn(f, in->target, state, init_empty);
	}

	ArenaMark mark = arena_mark(f->cg->arena);
	f->fn = fn;
	f->clobbers = 0;
	x86_layout_fn(f);
	x86_make_fn(f);
	f->fn_clobber[i] = f->clobbers & (X86_CALLER_MASK | X86_XMM_MASK);
	state[i] = 2;
	arena_release(f->cg->arena, &mark);
}

static void init_x86_fn (X86Fn *f, IR *ir)
{
	uint32_t max_regs = 1;
	uint32_t max_instrs = 1;
	for (uint32_t i = 0; i < ir->fn_count; i++) {
		if (ir->fns[i].reg_count > max_regs)
			max_regs = ir->fns[i].reg_count;
		if (ir->fns[i].count > max_instrs)
			max_instrs = ir->fns[i].count;
	}

	uint32_t max_moves = max_regs > 6 ? max_regs : 6;
	f->fn_clobber = arena_alloc(f->cg->arena,
			(size_t)(ir->fn_count + 1) * sizeof(uint64_t));

	for (uint32_t i = 0; i <= ir->fn_count; i++)
		f->fn_clobber[i] = X86_CALLER_MASK | X86_XMM_MASK;

	f->regs = arena_alloc(f->cg->arena, (size_t)max_regs * sizeof(Reg));
	f->blocks = arena_alloc(f->cg->arena, (size_t)max_instrs * sizeof(uint32_t));
	f->edges = arena_alloc(f->cg->arena, (size_t)(max_instrs + 1) * sizeof(EdgeMoves));
	f->saves = arena_alloc(f->cg->arena, (size_t)(max_instrs + 1) * sizeof(uint64_t));
	f->frees = arena_alloc(f->cg->arena, (size_t)(max_instrs + 1) * sizeof(uint64_t));
	f->stub_done = arena_alloc(f->cg->arena, (size_t)max_instrs);
	if (f->cg->dwarf) {
		f->dw_labeled = arena_alloc(f->cg->arena, (size_t)max_instrs + 1);
		f->dw_inline = arena_alloc(f->cg->arena, (size_t)(ir->debug.inline_count > max_instrs
				? ir->debug.inline_count : max_instrs) * 2 + 2);
	}
	f->moves = arena_alloc(f->cg->arena, (size_t)max_moves * sizeof(PMove));
	f->fmoves = arena_alloc(f->cg->arena, (size_t)max_moves * sizeof(PMove));
	f->pm_regs = arena_alloc(f->cg->arena, PM_MAX_REGS * sizeof(PMove));
	f->acts = arena_alloc(f->cg->arena, (size_t)max_moves * sizeof(PMAction));
}

int x86_dwarf_reg (unsigned home)
{
	static const uint8_t map[14] = { 0, 2, 1, 4, 5, 8, 9, 10, 11, 3, 12, 13, 14, 15 };

	if (home >= X86_XMM_BASE) return 17 + (int)(home - X86_XMM_BASE);
	return home < 14 ? map[home] : 0;
}

int32_t x86_dwarf_slot (uint32_t slot)
{
	return -(int32_t)slot - 8;
}

int gen_x86_64 (CodeGen *c)
{
	IR *ir = c->ir;
	X86Fn f = {0};
	f.cg = c;
	init_x86_fn(&f, ir);

	uint8_t *state = arena_alloc(c->arena, ir->fn_count + 1);
	memset(state, 0, ir->fn_count + 1);

	int init_empty = ir->fns[ir->init_fn].count <= 1;

	if (c->dwarf) dwarf_make_file(c, c->source);
	x86_make_globals(c);
	x86_make_strings(c);
	x86_make_jump_tables(c);
	cg_printf(c, "\t.text\n");

	for (uint32_t i = 0; i < ir->fn_count; i++)
		gen_fn(&f, i, state, init_empty);

	make_entry(c, !init_empty);
	cg_printf(c, "\t.section .note.GNU-stack,\"\",@progbits\n");
	if (c->dwarf) dwarf_make_sections(c);

	return 0;
}
