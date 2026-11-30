#include "codegen/x86-64/common.h"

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
		*n = x86_make_rmw(f, i);
		if (*n) return *n;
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
		*n = x86_make_rmw(f, i);
		if (*n) return *n;
		x86_make_move(f, i);
		return 1;
	case IR_EXTEND: x86_make_move(f, i); return 1;
	default: return 0;
	}
}

static int make_alu_instr (X86Fn *f, IRInstr *i, int *n)
{
	switch (i->op)
	{
	case IR_ADD: case IR_SUB: case IR_AND_A: case IR_OR_A: case IR_MUL: case IR_XOR:
		return x86_make_arith(f, i);
	case IR_DIV: case IR_MOD: x86_make_divmod(f, i); return 1;
	case IR_RS: x86_make_shift(f, i); return 1;
	case IR_LS:
		*n = x86_try_mul_add(f, i);
		if (*n) return *n;
		x86_make_shift(f, i);
		return 1;
	case IR_NEG: x86_make_unary(f, i, "neg"); return 1;
	case IR_NOT_A: x86_make_unary(f, i, "not"); return 1;
	case IR_NOT_L: x86_make_not_l(f, i); return 1;
	case IR_SELECT: x86_make_select(f, i); return 1;
	case IR_EQ: case IR_NE: case IR_GT: case IR_GE: case IR_LT: case IR_LE:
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
	dwarf_make_loc(f->cg, i->line);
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

static void make_body (X86Fn *f)
{
	IR *ir = f->cg->ir;
	IRFn *fn = f->fn;
	IRInstr *instr, *last;
	uint32_t idx = (uint32_t)(fn - ir->fns);
	int guard = idx == ir->init_fn && fn->count > 1;
	uint32_t i = 0;
	int dead = 0;

	while (i < fn->count) {
		instr = ir->instrs + fn->start + i;
		if (instr->op == IR_LABEL) {
			x86_make_stubs_at(f, instr->target, i != 0 && !dead);
			dead = 0;
		}
		if (dead) {
			i++;
			continue;
		}
		if (guard && ends_with_ret(ir, fn, i))
			cg_printf(f->cg, ".LIG%u:\n", idx);
		if (f->ctx.save_in[i]) x86_move_saved(f, f->ctx.save_in[i], 0);
		if (!i) cg_printf(f->cg, ".LS%u:\n", idx);
		uint32_t n = make_instr(f, instr);
		last = instr + n - 1;
		dead = last->op == IR_RET || last->op == IR_JMP
				|| last->op == IR_JMP_TBL || x86_const_jump(f, last);
		if (!dead) x86_make_edge(f, i + n - 1, 0);
		i += n;
	}
}

void x86_make_fn (X86Fn *f)
{
	CodeGen *c = f->cg;
	IRFn *fn = f->fn;

	cg_printf(c, "\t.p2align 4\n\t%s ", fn->is_pub ? ".globl" : ".local");
	cg_printf(c, "%s", fn->sym);
	cg_printf(c, "\n\t.type ");
	cg_printf(c, "%s", fn->sym);
	cg_printf(c, ", @function\n\t.cfi_startproc\n");
	cg_printf(c, "%s", fn->sym);

	cg_printf(c, ":\n");
	c->dwarf_line = 0;
	dwarf_make_loc(c, fn->line);
	if (f->frame) {
		cg_printf(c, "\tsubq $%u, %%rsp\n", f->frame);
		cg_printf(c, "\t.cfi_def_cfa_offset %u\n", f->frame + 8);
	} else {
		cg_printf(c, "\t.cfi_def_cfa %%rsp, 8\n");
	}
	uint32_t idx = (uint32_t)(fn - c->ir->fns);

	memset(f->stub_done, 0, fn->count);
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
}
