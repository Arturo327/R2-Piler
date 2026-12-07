#include "codegen/x86-64/common.h"

static void make_action (X86Fn *f, const PMAction *a)
{
	switch (a->kind)
	{
	case PM_ACT_STORE:
		cg_printf(f->cg, "\tmov%c %s, %d(%s)\n", x86_mem_suf[a->size],
			reg_name(a->from, a->size), x86_slot_off(f, a->slot), f->base);
		return;
	case PM_ACT_LOAD:
		uint8_t w;
		const char *op = x86_load_op_bits(a->size, a->sign, &w);
		x86_clobber(f, a->to);
		cg_printf(f->cg, "\t%s %d(%s), %s\n", op,
				x86_slot_off(f, a->slot), f->base, reg_name(a->to, w));
		return;
	case PM_ACT_SWAP:
		x86_clobber(f, a->from);
		x86_clobber(f, a->to);
		cg_printf(f->cg, "\txchgq %s, %s\n",
				reg_name(a->from, 8), reg_name(a->to, 8));
		return;
	case PM_ACT_MOVE:
		x86_clobber(f, a->to);
		cg_printf(f->cg, "\tmovq %s, %s\n",
				reg_name(a->from, 8), reg_name(a->to, 8));
		return;
	default:
		return;
	}
}

static void make_xaction (X86Fn *f, const PMAction *a)
{
	const char *suf = a->size == 4 ? "ss" : "sd";

	switch (a->kind)
	{
	case PM_ACT_STORE:
		cg_printf(f->cg, "\tmov%s %%xmm%d, %d(%s)\n", suf, a->from,
				x86_slot_off(f, a->slot), f->base);
		return;
	case PM_ACT_LOAD:
		x86_clobber(f, (uint8_t)(X86_XMM_BASE + a->to));
		cg_printf(f->cg, "\tmov%s %d(%s), %%xmm%d\n", suf,
				x86_slot_off(f, a->slot), f->base, a->to);
		return;
	case PM_ACT_SWAP:
		x86_clobber(f, (uint8_t)(X86_XMM_BASE + a->from));
		x86_clobber(f, (uint8_t)(X86_XMM_BASE + a->to));
		cg_printf(f->cg, "\tmovaps %%xmm%d, %%xmm%d\n\tmovaps %%xmm%d, %%xmm%d\n"
				"\tmovaps %%xmm%d, %%xmm%d\n", a->from, X86_FSCR1,
				a->to, a->from, X86_FSCR1, a->to);
		return;
	case PM_ACT_MOVE:
		x86_clobber(f, (uint8_t)(X86_XMM_BASE + a->to));
		cg_printf(f->cg, "\tmovaps %%xmm%d, %%xmm%d\n", a->from, a->to);
		return;
	default:
		return;
	}
}

void x86_xmm_parallel_move (X86Fn *f, PMove *moves, uint32_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		if (moves[k].from >= X86_XMM_BASE) moves[k].from -= X86_XMM_BASE;
		if (moves[k].to >= X86_XMM_BASE) moves[k].to -= X86_XMM_BASE;
	}
	uint32_t n = parallel_actions(moves, count, f->acts, f->pm_regs);

	for (uint32_t i = 0; i < n; i++)
		make_xaction(f, f->acts + i);
}

void x86_parallel_move (X86Fn *f, PMove *moves, uint32_t count)
{
	uint32_t n = parallel_actions(moves, count, f->acts, f->pm_regs);

	for (uint32_t i = 0; i < n; i++)
		make_action(f, f->acts + i);
}

static uint32_t param_group (X86Fn *f, IRInstr *first)
{
	IRInstr *end = f->cg->ir->instrs + f->fn->start + f->fn->count;
	uint32_t n = 0;

	while (first + n < end && first[n].op == IR_PARAM) n++;
	return n;
}

static uint32_t build_param_moves (X86Fn *f, IRInstr *first, uint32_t n)
{
	uint32_t count = 0;

	for (uint32_t k = 0; k < n; k++) {
		IRInstr *p = first + k;
		Reg *r = f->regs + p->dst;
		uint32_t reg = 0, off = 0;
		int h = r->home[f->blk];

		if (!r->uses || h == VR_NO_HOME) continue;
		if (x86_abi_slot(f->fn, first, k, &reg, &off) != XA_GP) continue;
		f->moves[count].from = (int8_t)x86_arg_regs[reg];
		f->moves[count].to = h >= 0 ? (int8_t)h : PM_SLOT;
		f->moves[count].slot = r->slot;
		f->moves[count].size = types[f->fn->reg_types[p->dst]].size;
		f->moves[count].sign = types[f->fn->reg_types[p->dst]].sign;
		count++;
	}
	return count;
}

static uint32_t build_fparam_moves (X86Fn *f, IRInstr *first, uint32_t n)
{
	uint32_t count = 0;

	for (uint32_t k = 0; k < n; k++) {
		IRInstr *p = first + k;
		Reg *r = f->regs + p->dst;
		uint32_t reg = 0, off = 0;
		int h = r->home[f->blk];

		if (!r->uses || h == VR_NO_HOME) continue;
		if (x86_abi_slot(f->fn, first, k, &reg, &off) != XA_SSE) continue;
		f->fmoves[count].from = (int8_t)(X86_XMM_BASE + reg);
		f->fmoves[count].to = h >= X86_XMM_BASE ? (int8_t)h : PM_SLOT;
		f->fmoves[count].slot = r->slot;
		f->fmoves[count].size = types[type_unconst_of(p->data_type)].size;
		f->fmoves[count].sign = 0;
		count++;
	}
	return count;
}

static void make_stack_param (X86Fn *f, IRInstr *p, uint32_t off)
{
	uint64_t keep = f->pool;
	uint8_t w = x86_work_reg(f, p->dst, 0);

	cg_printf(f->cg, "\tmovq %u(%s), %s\n",
			(f->frame ? f->frame + 8 : 8) + off, f->base, reg_name(w, 8));
	x86_store_reg(f, w, p->dst);
	f->pool = keep;
}

int x86_make_param (X86Fn *f, IRInstr *i)
{
	uint32_t n = param_group(f, i);
	uint32_t count = build_param_moves(f, i, n);

	for (uint32_t k = 0; k < n; k++)
		f->busy |= x86_home_bit(f, i[k].dst);
	x86_parallel_move(f, f->moves, count);
	x86_xmm_parallel_move(f, f->fmoves, build_fparam_moves(f, i, n));
	for (uint32_t k = 0; k < n; k++) {
		uint32_t reg = 0, off = 0;
		int kind = x86_abi_slot(f->fn, i, k, &reg, &off);

		if (kind == XA_STACK && type_is_float(f->fn->reg_types[i[k].dst]))
			x86_make_fstack_param(f, i + k, off);
		else if (kind == XA_STACK && f->regs[i[k].dst].uses)
			make_stack_param(f, i + k, off);
	}
	return (int)n;
}

void x86_make_move (X86Fn *f, IRInstr *i)
{
	if (i->dst == i->src1) return;
	if (f->regs[i->src1].cstate == VR_CONST) {
		x86_store_imm(f, i->dst, x86_const_ext(f, i->src1));
		return;
	}
	if (type_is_float(f->fn->reg_types[i->dst])
			&& type_is_float(f->fn->reg_types[i->src1])) {
		x86_make_fmove(f, i);
		return;
	}
	int widen = types[f->fn->reg_types[i->dst]].size > types[f->fn->reg_types[i->src1]].size;
	int p = x86_phys_reg(f, i->src1);
	int pd = x86_phys_reg(f, i->dst);

	if (!widen && f->regs[i->dst].home[f->blk] == VR_SPILL
			&& f->regs[i->src1].home[f->blk] == VR_SPILL
			&& f->regs[i->dst].slot != 0
			&& f->regs[i->dst].slot == f->regs[i->src1].slot)
		return;
	if (!widen && p >= 0 && pd >= 0) {
		if (!f->regs[i->dst].uses) return;
		if (same_rep(f->fn, i->dst, i->src1)) {
			if (p == pd) return;
			x86_clobber(f, (uint8_t)pd);
			cg_printf(f->cg, "\tmovq %s, %s\n",
					reg_name((uint8_t)p, 8), reg_name((uint8_t)pd, 8));
			return;
		}
		x86_store_reg(f, (uint8_t)p, i->dst);
		return;
	}
	if (!widen && p >= 0) {
		x86_store_reg(f, (uint8_t)p, i->dst);
		return;
	}
	uint8_t w = x86_work_reg(f, i->dst, 0);

	if (widen) x86_load_reg64(f, w, i->src1);
	else x86_load_reg(f, w, i->src1);
	x86_store_reg(f, w, i->dst);
}

uint32_t x86_move_scratch (X86Fn *f, IRInstr *i, const int8_t *h)
{
	if (i->dst == i->src1 || h[SC_DST] != VR_SPILL) return 0;
	if (f->regs[i->src1].cstate != VR_CONST)
		return h[SC_SRC1] == VR_SPILL || f->regs[i->src1].cstate == VR_GLOBAL;
	int64_t v = x86_const_ext(f, i->src1);
	return types[f->fn->reg_types[i->dst]].size == 8 && v != (int32_t)v;
}

uint32_t x86_const_scratch (X86Fn *f, IRInstr *i, const int8_t *h)
{
	if (h[SC_DST] != VR_SPILL) return 0;
	if (type_is_float(f->fn->reg_types[i->dst])) return i->imm64 != 0;
	return types[f->fn->reg_types[i->dst]].size == 8
		&& i->imm64 != (int32_t)i->imm64;
}
