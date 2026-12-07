#include "codegen/x86-64/common.h"

static IRInstr *group_call (IRInstr *arg, IRInstr *end)
{
	while (arg < end && arg->op == IR_ARG) arg++;
	return arg;
}

static void move_call_live (X86Fn *f, IRInstr *call, int restore)
{
	uint32_t at = (uint32_t)(call - (f->cg->ir->instrs + f->fn->start));
	uint64_t keep = f->ctx.save[at] & ~X86_CALLEE_MASK;

	x86_move_saved(f, keep, restore);
}

static void protect_args (X86Fn *f, IRInstr *first, uint32_t n)
{
	f->busy |= ARG_REGS_MASK;
	for (uint32_t k = 0; k < n; k++)
		f->busy |= x86_home_bit(f, first[k].src1);
}

static void copy_ind_callee (X86Fn *f, IRInstr *call)
{
	uint64_t busy = f->busy;

	f->busy |= 1ull << RAX;
	f->ind_callee = x86_grab(f);
	f->busy = busy;
	x86_load_reg64(f, f->ind_callee, call->src1);
}

static void make_stack_arg (X86Fn *f, IRInstr *a, uint32_t off, int tail)
{
	uint32_t at = (tail ? (f->frame ? f->frame + 8 : 8) : 0) + off;
	const char *base = tail ? f->base : "%rsp";
	int is_const = f->regs[a->src1].cstate == VR_CONST;
	int64_t v = is_const ? x86_const_ext(f, a->src1) : 0;
	int p = x86_phys_reg(f, a->src1);
	uint64_t keep = f->pool;

	if (is_const && v == (int32_t)v) {
		cg_printf(f->cg, "\tmovq $%lld, %u(%s)\n", (long long)v, at, base);
		return;
	}

	uint8_t w = p >= 0 ? (uint8_t)p : x86_grab(f);
	if (p < 0) x86_load_reg(f, w, a->src1);
	cg_printf(f->cg, "\tmovq %s, %u(%s)\n", reg_name(w, 8), at, base);
	f->pool = keep;
}

static uint32_t build_arg_moves (X86Fn *f, IRInstr *first, uint32_t n)
{
	uint32_t count = 0;

	for (uint32_t k = 0; k < n; k++) {
		IRInstr *a = first + k;
		uint32_t src = a->src1, reg = 0, off = 0;

		if (x86_abi_slot(f->fn, first, k, &reg, &off) != XA_GP) continue;
		int p = x86_phys_reg(f, src);
		if (f->regs[src].cstate == VR_CONST || f->regs[src].cstate == VR_GLOBAL)
			continue;

		f->moves[count].from = p >= 0 ? (int8_t)p : PM_SLOT;
		f->moves[count].to = (int8_t)x86_arg_regs[reg];
		f->moves[count].slot = f->regs[src].slot;
		f->moves[count].size = types[f->fn->reg_types[src]].size;
		f->moves[count].sign = types[f->fn->reg_types[src]].sign;
		count++;
	}
	return count;
}

static void remat_args (X86Fn *f, IRInstr *first, uint32_t n)
{
	for (uint32_t k = 0; k < n; k++) {
		IRInstr *a = first + k;
		uint32_t reg = 0, off = 0;
		uint8_t c = f->regs[a->src1].cstate;

		if (x86_abi_slot(f->fn, first, k, &reg, &off) != XA_GP) continue;
		if (c != VR_CONST && c != VR_GLOBAL) continue;
		x86_load_reg(f, x86_arg_regs[reg], a->src1);
	}
}

static uint32_t build_farg_moves (X86Fn *f, IRInstr *first, uint32_t n)
{
	uint32_t count = 0;

	for (uint32_t k = 0; k < n; k++) {
		uint32_t src = first[k].src1, reg = 0, off = 0;
		int8_t h = f->regs[src].home[f->blk];

		if (x86_abi_slot(f->fn, first, k, &reg, &off) != XA_SSE) continue;
		f->fmoves[count].from = h >= X86_XMM_BASE ? h : PM_SLOT;
		f->fmoves[count].to = (int8_t)(X86_XMM_BASE + reg);
		f->fmoves[count].slot = f->regs[src].slot;
		f->fmoves[count].size = types[type_unconst_of(f->fn->reg_types[src])].size;
		f->fmoves[count].sign = 0;
		count++;
	}
	return count;
}

int x86_make_arg (X86Fn *f, IRInstr *i)
{
	IRInstr *end = f->cg->ir->instrs + f->fn->start + f->fn->count;
	IRInstr *call = group_call(i, end);
	uint32_t n = (uint32_t)(call - i);
	uint32_t blk = f->blk;
	int tail = cg_is_tail_call(f->cg->ir, f->fn, f->regs, &f->ctx, call);

	if (i->target != 0) return 1;
	x86_check_arg_group(f, i, end);
	f->blk = blk;
	if (!tail) move_call_live(f, call, 0);

	protect_args(f, i, n);
	if (call->op == IR_CALL_IND) copy_ind_callee(f, call);
	for (uint32_t k = 0; k < n; k++) {
		uint32_t reg = 0, off = 0;
		int kind = x86_abi_slot(f->fn, i, k, &reg, &off);

		if (kind == XA_STACK && type_is_float(f->fn->reg_types[i[k].src1]))
			x86_make_fstack_arg(f, i + k, off, tail);
		else if (kind == XA_STACK)
			make_stack_arg(f, i + k, off, tail);
	}

	uint32_t count = build_arg_moves(f, i, n);
	x86_parallel_move(f, f->moves, count);
	x86_xmm_parallel_move(f, f->fmoves, build_farg_moves(f, i, n));
	remat_args(f, i, n);
	return (int)n;
}

static void store_call_pair (X86Fn *f, IRInstr *call, IRInstr *hi)
{
	IRInstr *ins[2] = { call, hi };
	uint8_t src[2] = { RAX, RDX };
	uint32_t n = 0;

	for (int k = 0; k < 2; k++) {
		uint32_t v = ins[k]->dst;
		if (v == NO_REG || !f->regs[v].uses) continue;
		TypeId t = f->fn->reg_types[v];
		int p = x86_phys_reg(f, v);
		f->moves[n].from = (int8_t)src[k];
		f->moves[n].to = p >= 0 ? (int8_t)p : PM_SLOT;
		f->moves[n].slot = f->regs[v].slot;
		f->moves[n].size = types[t].size;
		f->moves[n].sign = types[t].sign;
		n++;
	}
	x86_parallel_move(f, f->moves, n);
}

int x86_make_call (X86Fn *f, IRInstr *i)
{
	CodeGen *c = f->cg;
	IRInstr *end = c->ir->instrs + f->fn->start + f->fn->count;
	IRInstr *hi = x86_next_live(f, i, end);
	int pair = hi != end && hi->op == IR_RETHI;
	int ind = i->op == IR_CALL_IND;

	f->clobbers |= x86_call_clobbers(f, i);
	if (i->argc == 0) move_call_live(f, i, 0);
	if (ind && i->argc == 0) copy_ind_callee(f, i);
	if (ind || c->ir->fns[i->target].is_extern) {
		uint32_t sse = x86_call_sse_count(f, i);

		if (sse) cg_printf(c, "\tmovl $%u, %%eax\n", sse);
		else cg_printf(c, "\txorl %%eax, %%eax\n");
	}
	if (ind) cg_printf(c, "\tcall *%s\n", reg_name(f->ind_callee, 8));
	else cg_printf(c, "\tcall %s\n", c->ir->fns[i->target].sym);

	if (pair) store_call_pair(f, i, hi);
	else if (i->dst != NO_REG && type_is_float(f->fn->reg_types[i->dst]))
		x86_fstore(f, 0, i->dst);
	else if (i->dst != NO_REG)
		x86_store_reg(f, RAX, i->dst);
	move_call_live(f, i, 1);
	return pair ? (int)(hi - i) + 1 : 1;
}

static void load_ret_pair (X86Fn *f, IRInstr *i)
{
	int a = x86_phys_reg(f, i->src1);
	int b = x86_phys_reg(f, i->src2);

	x86_take_fixed(f, RAX, i->src1);
	x86_take_fixed(f, RDX, i->src2);
	if (a == RDX && b == RAX) {
		cg_printf(f->cg, "\txchgq %%rax, %%rdx\n");
		return;
	}
	if (b == RAX) {
		x86_load_reg(f, RDX, i->src2);
		x86_load_reg(f, RAX, i->src1);
		return;
	}
	x86_load_reg(f, RAX, i->src1);
	x86_load_reg(f, RDX, i->src2);
}

void x86_make_ret (X86Fn *f, IRInstr *i)
{
	if (i->src2 != NO_REG) load_ret_pair(f, i);
	else if (i->src1 != NO_REG && type_is_float(f->fn->reg_types[i->src1]))
		x86_fload(f, 0, i->src1);
	else if (i->src1 != NO_REG) {
		x86_take_fixed(f, RAX, i->src1);
		x86_load_reg(f, RAX, i->src1);
	}
	x86_move_saved(f, f->ctx.restore_at[f->at], 1);
	if (!f->frame) {
		cg_printf(f->cg, "\tret\n");
		return;
	}
	cg_printf(f->cg, "\t.cfi_remember_state\n\taddq $%u, %%rsp\n", f->frame);
	cg_printf(f->cg, "\t.cfi_def_cfa_offset 8\n\tret\n\t.cfi_restore_state\n");
}

IRInstr *x86_tail_ret (IRInstr *call)
{
	IRInstr *n = call + 1;

	while (n->op == IR_LABEL) n++;
	return n;
}

int x86_make_tail_call (X86Fn *f, IRInstr *i)
{
	CodeGen *c = f->cg;
	IRInstr *ret = x86_tail_ret(i);
	if (!cg_is_tail_call(f->cg->ir, f->fn, f->regs, &f->ctx, i)) return 0;

	f->clobbers |= x86_call_clobbers(f, i);
	if (c->ir->fns + i->target == f->fn) {
		cg_printf(c, "\tjmp .LS%u\n", i->target);
	} else {
		x86_move_saved(f, f->ctx.restore_at[f->at], 1);
		if (f->frame) {
			uint64_t restored = f->ctx.restore_at[f->at] & X86_CALLEE_MASK;

			for (uint32_t k = 0; k < X86_REG_NUM; k++)
				if (restored >> k & 1)
					cg_printf(c, "\t.cfi_restore %s\n", reg_name((uint8_t)k, 8));
			cg_printf(c, "\t.cfi_remember_state\n\taddq $%u, %%rsp\n\t.cfi_def_cfa_offset 8\n",
					f->frame);
		}
		if (c->ir->fns[i->target].is_extern)
			cg_printf(c, "\tmovl $%u, %%eax\n", x86_call_sse_count(f, i));
		cg_printf(c, "\tjmp ");
		cg_printf(c, "%s", c->ir->fns[i->target].sym);
		cg_printf(c, "\n");
		if (f->frame) cg_printf(c, "\t.cfi_restore_state\n");
	}

	return ret == i + 1 ? 2 : 1;
}

uint32_t x86_arg_scratch (X86Fn *f, IRInstr *i, const int8_t *h)
{
	uint32_t need = 0, reg = 0, off = 0;
	uint8_t c = f->regs[i->src1].cstate;

	if (i->target == 0) {
		IRInstr *end = f->cg->ir->instrs + f->fn->start + f->fn->count;

		if (group_call(i, end)->op == IR_CALL_IND) need = 1;
	}
	if (x86_abi_kind(f, i, &reg, &off) != XA_STACK) return need;
	if (type_is_float(f->fn->reg_types[i->src1])) return need;
	if (c == VR_CONST) {
		int64_t v = x86_const_ext(f, i->src1);

		return need + (v != (int32_t)v);
	}
	return need + (h[SC_SRC1] == VR_SPILL || c == VR_GLOBAL);
}
