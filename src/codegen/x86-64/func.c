#include "codegen/x86-64/common.h"
#include "codegen/dwarf.h"

#include <string.h>

static int make_data_instr (X86Fn *f, IRInstr *i, int *n)
{
	switch (i->op)
	{
	case IR_CONST:
		if (f->regs[i->dst].cstate != VR_CONST) x86_store_imm(f, i->dst, i->imm64);
		return 1;
	case IR_PARAM: return x86_make_param(f, i);
	case IR_LD_GLOBAL:
		if (!type_is_float(i->data_type)) {
			*n = x86_make_rmw(f, i);
			if (*n) return *n;
		}
		x86_make_ld_global(f, i);
		return 1;
	case IR_STR_GLOBAL: x86_make_str_global(f, i); return 1;
	case IR_ADDR_LOCAL: x86_make_addr_local(f, i); return 1;
	case IR_ADDR_GLOBAL: x86_make_addr_global(f, i); return 1;
	case IR_LD_PTR: x86_make_ld_ptr(f, i); return 1;
	case IR_STR_PTR: x86_make_str_ptr(f, i); return 1;
	case IR_LD_LOCAL: x86_make_ld_local(f, i); return 1;
	case IR_STR_LOCAL: x86_make_str_local(f, i); return 1;
	case IR_STR_LIT: x86_make_str_lit(f, i); return 1;
	case IR_FN_ADDR: x86_make_fn_addr(f, i); return 1;
	case IR_MOVE:
		if (!type_is_float(i->data_type)) {
			*n = x86_make_rmw(f, i);
			if (*n) return *n;
		}
		x86_make_move(f, i);
		return 1;
	case IR_EXTEND: x86_make_move(f, i); return 1;
	case IR_CVT: x86_make_cvt(f, i); return 1;
	default: return 0;
	}
}

static int make_alu_instr (X86Fn *f, IRInstr *i, int *n)
{
	switch (i->op)
	{
	case IR_ADD: case IR_SUB: case IR_AND_A: case IR_OR_A: case IR_MUL: case IR_XOR:
		if (type_is_float(i->data_type)) { x86_make_farith(f, i); return 1; }
		return x86_make_arith(f, i);
	case IR_DIV:
		if (type_is_float(i->data_type)) { x86_make_farith(f, i); return 1; }
		x86_make_divmod(f, i); return 1;
	case IR_MOD: x86_make_divmod(f, i); return 1;
	case IR_RS: x86_make_shift(f, i); return 1;
	case IR_LS:
		*n = x86_try_mul_add(f, i);
		if (*n) return *n;
		x86_make_shift(f, i);
		return 1;
	case IR_NEG:
		if (type_is_float(i->data_type)) { x86_make_fneg(f, i); return 1; }
		x86_make_unary(f, i, "neg"); return 1;
	case IR_NOT_A: x86_make_unary(f, i, "not"); return 1;
	case IR_NOT_L: x86_make_not_l(f, i); return 1;
	case IR_SELECT: x86_make_select(f, i); return 1;
	case IR_EQ: case IR_NE: case IR_GT: case IR_GE: case IR_LT: case IR_LE:
		if (type_is_float(i->data_type)) { x86_make_fcmp(f, i); return 1; }
		return x86_make_cmp_instr(f, i);
	default: return 0;
	}
}

static int make_flow_instr (X86Fn *f, IRInstr *i, int *n)
{
	switch (i->op)
	{
	case IR_LABEL: case IR_JMP: case IR_JZ: case IR_JNZ: x86_make_jump(f, i); return 1;
	case IR_JMP_TBL: x86_make_jump_table(f, i); return 1;
	case IR_ARG: return x86_make_arg(f, i);
	case IR_CALL:
		*n = x86_make_tail_call(f, i);
		if (*n) return *n;
		return x86_make_call(f, i);
	case IR_CALL_IND: return x86_make_call(f, i);
	case IR_RET: x86_make_ret(f, i); return 1;
	default: return 1;
	}
}

static int make_instr (X86Fn *f, IRInstr *i)
{
	uint32_t at = (uint32_t)(i - (f->cg->ir->instrs + f->fn->start));
	int n = 0;

	if (cg_is_silent(f->regs, f->ctx.dead + at, i)) return 1;
	if (f->cg->dwarf) dwarf_make_loc(f->cg, i->line);
	x86_begin_instr(f, i);
	if (x86_try_rmw_inplace(f, i)) return 1;
	int consumed = make_data_instr(f, i, &n);

	if (consumed) return consumed;
	consumed = make_alu_instr(f, i, &n);
	if (consumed) return consumed;
	return make_flow_instr(f, i, &n);
}

static int ends_with_ret (IR *ir, IRFn *fn, uint32_t i)
{
	IRInstr *in = ir->instrs + fn->start + i;

	if (in->op == IR_RET && i + 1 == fn->count) return 1;
	return in->op == IR_CALL && i + 2 == fn->count
		&& ir->instrs[fn->start + i + 1].op == IR_RET;
}

static int guard_label (X86Fn *f, IRInstr *instr, uint32_t i, int guard)
{
	IR *ir = f->cg->ir;

	if (!guard || !ends_with_ret(ir, f->fn, i)) return 0;
	return instr->op != IR_CALL || cg_is_tail_call(ir, f->fn, f->regs, &f->ctx, instr);
}

static void make_dw_markers (X86Fn *f, uint32_t i, uint32_t idx, uint32_t *block)
{
	IR *ir = f->cg->ir;
	uint32_t b = f->ctx.ins_block[i];

	if (b != *block) {
		cg_printf(f->cg, ".Ldw_b%u_%u:\n", idx, b);
		f->dw_labeled[b] = 1;
		*block = b;
	}
	for (uint32_t k = 0; k < ir->debug.inline_count; k++) {
		IRDInline *in = ir->debug.inlines + k;

		if (in->caller != idx) continue;
		if (!f->dw_inline[k * 2] && i >= in->start) {
			cg_printf(f->cg, ".Ldw_i%u_s:\n", k);
			f->dw_inline[k * 2] = 1;
		}
		if (!f->dw_inline[k * 2 + 1] && i >= in->end) {
			cg_printf(f->cg, ".Ldw_i%u_e:\n", k);
			f->dw_inline[k * 2 + 1] = 1;
		}
	}
}

static void make_body (X86Fn *f)
{
	IR *ir = f->cg->ir;
	IRFn *fn = f->fn;
	IRInstr *instr, *last;
	uint32_t idx = (uint32_t)(fn - ir->fns);
	int guard = idx == ir->init_fn && fn->count > 1;
	uint32_t i = 0;
	int dead = 0;
	uint32_t block = UINT32_MAX;

	if (f->cg->dwarf) {
		f->cg->dwarf_line = 0;
		dwarf_make_loc(f->cg, fn->line);
		cg_printf(f->cg, ".Ldw_fn%u:\n", idx);
		memset(f->dw_inline, 0, ir->debug.inline_count * 2);
	}
	while (i < fn->count) {
		instr = ir->instrs + fn->start + i;
		if (f->cg->dwarf) cg_printf(f->cg, ".Ldw_i%u_%u:\n", idx, i);
		if (f->cg->dwarf && !dead) make_dw_markers(f, i, idx, &block);
		if (instr->op == IR_LABEL) dead = 0;
		if (dead) {
			i++;
			continue;
		}
		if (guard_label(f, instr, i, guard))
			cg_printf(f->cg, ".LIG%u:\n", idx);
		if (f->ctx.save_in[i]) x86_move_saved(f, f->ctx.save_in[i], 0);
		if (!i) cg_printf(f->cg, ".LS%u:\n", idx);
		uint32_t n = make_instr(f, instr);

		if (f->cg->dwarf)
			for (uint32_t k = 1; k < n && i + k < fn->count; k++)
				cg_printf(f->cg, ".Ldw_i%u_%u:\n", idx, i + k);
		last = instr + n - 1;
		dead = last->op == IR_RET || last->op == IR_JMP
				|| last->op == IR_JMP_TBL || x86_const_jump(f, last);
		if (!dead) x86_make_edge(f, i + n - 1, 0);
		i += n;
	}
	if (f->cg->dwarf)
		for (uint32_t k = 0; k < ir->debug.inline_count; k++) {
			IRDInline *in = ir->debug.inlines + k;

			if (in->caller != idx) continue;
			if (!f->dw_inline[k * 2]) cg_printf(f->cg, ".Ldw_i%u_s:\n", k);
			if (!f->dw_inline[k * 2 + 1]) cg_printf(f->cg, ".Ldw_i%u_e:\n", k);
		}
}

static void make_dw_capture (X86Fn *f)
{
	CodeGen *c = f->cg;
	IRFn *fn = f->fn;
	uint32_t idx = (uint32_t)(fn - c->ir->fns);
	DwFnData d = { .fn = idx, .block_count = f->ctx.block_count,
		.frame = f->frame, .labeled = f->dw_labeled,
		.block_of = f->ctx.ins_block };

	if (fn->reg_count) {
		d.cstate = arena_alloc(c->arena, fn->reg_count);
		d.homes = f->regs[0].home;
		d.slots = arena_alloc(c->arena, fn->reg_count * sizeof(uint32_t));
		d.cvals = arena_alloc(c->arena, fn->reg_count * sizeof(int64_t));
		for (uint32_t r = 0; r < fn->reg_count; r++) {
			d.cstate[r] = f->regs[r].cstate;
			d.slots[r] = f->regs[r].slot;
			d.cvals[r] = f->regs[r].cval;
		}
	}
	cg_printf(c, ".Ldw_fn%u_end:\n", idx);
	dwarf_capture(c, &d);
}

void x86_make_fn (X86Fn *f)
{
	CodeGen *c = f->cg;
	IRFn *fn = f->fn;

	cg_printf(c, "\t.p2align 4\n");
	if (fn->is_weak) cg_printf(c, "\t.weak %s\n", fn->sym);
	else cg_printf(c, "\t%s %s\n", fn->is_pub ? ".globl" : ".local", fn->sym);
	cg_printf(c, "\t.type ");
	cg_printf(c, "%s", fn->sym);
	cg_printf(c, ", @function\n\t.cfi_startproc\n");
	cg_printf(c, "%s", fn->sym);

	cg_printf(c, ":\n");
	if (f->frame) {
		cg_printf(c, "\tsubq $%u, %%rsp\n", f->frame);
		cg_printf(c, "\t.cfi_def_cfa_offset %u\n", f->frame + 8);
	} else {
		cg_printf(c, "\t.cfi_def_cfa %%rsp, 8\n");
	}
	uint32_t idx = (uint32_t)(fn - c->ir->fns);

	memset(f->stub_done, 0, fn->count);
	if (c->dwarf) memset(f->dw_labeled, 0, fn->count + 1);
	if (idx == c->ir->init_fn && fn->count > 1) {
		cg_printf(c, "\tcmpb $0, __r2_init_guard_%s(%%rip)\n", c->ir->mod);
		cg_printf(c, "\tjne .LIG%u\n", idx);
		cg_printf(c, "\tmovb $1, __r2_init_guard_%s(%%rip)\n", c->ir->mod);
	}

	make_body(f);
	x86_make_stubs(f);

	cg_printf(c, "\t.cfi_endproc\n\t.size ");
	cg_printf(c, "%s", fn->sym);
	cg_printf(c, ", .-");
	cg_printf(c, "%s", fn->sym);
	cg_printf(c, "\n");
	if (c->dwarf) make_dw_capture(f);
}
