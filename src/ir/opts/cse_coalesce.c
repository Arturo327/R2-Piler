#include "ir/opts/common.h"

int opt_coalesce (Optimizer *opt, OptFn *f)
{
	IRInstr *code = opt->ir->instrs + f->fn->start;
	int changed = 0;

	for (uint32_t i = 0; i < f->fn->count; i++) {
		IRInstr *a = code + i;
		IRInstr *m;
		int can = (is_deletable[a->op] && a->op != IR_MOVE && a->op != IR_CVT)
				|| a->op == IR_CALL || a->op == IR_CALL_IND
				|| a->op == IR_DIV || a->op == IR_MOD;

		if (!can || a->dst == NO_REG) continue;
		if (f->defs[a->dst] != 1 || f->uses[a->dst] != 1) continue;
		if (reg_addressed(f->fn, a->dst)) continue;

		m = next_real(code, i + 1, f->fn->count);
		if (!m || m->op != IR_MOVE || m->src1 != a->dst || m->dst == a->dst) continue;
		if (reg_addressed(f->fn, m->dst)) continue;
		if (!same_rep(f->fn, a->dst, m->dst)) continue;

		a->dst = m->dst;
		kill_instr(m);
		changed = 1;
	}
	return changed;
}

static const uint8_t cse_cost[IR_COUNT] = {
	[IR_MUL] = 1, [IR_DIV] = 1, [IR_MOD] = 1,
	[IR_ADD] = 1, [IR_LD_PTR] = 1, [IR_ADDR_LOCAL] = 1
};

static void cse_kill (OptFn *f, uint32_t reg)
{
	uint32_t keep = 0;

	for (uint32_t k = 0; k < f->cse_count; k++) {
		CseEntry *e = f->cse + k;

		if (e->dst == reg || e->src1 == reg || e->src2 == reg) continue;
		f->cse[keep++] = *e;
	}
	f->cse_count = keep;
}

static int same_operand (Optimizer *opt, OptFn *f, uint32_t a, uint32_t b)
{
	if (a == b) return 1;
	if (a == NO_REG || b == NO_REG) return 0;
	if (f->defs[a] != 1 || f->defs[b] != 1) return 0;
	if (reg_addressed(f->fn, a) || reg_addressed(f->fn, b)) return 0;

	IRInstr *da = opt->ir->instrs + f->def_at[a];
	IRInstr *db = opt->ir->instrs + f->def_at[b];
	if (da->op != IR_CONST || db->op != IR_CONST) return 0;
	if (f->fn->reg_types[a] != f->fn->reg_types[b]) return 0;
	return norm_val((uint64_t)da->imm64, f->fn->reg_types[a])
			== norm_val((uint64_t)db->imm64, f->fn->reg_types[b]);
}

static CseEntry *cse_find (Optimizer *opt, OptFn *f, IRInstr *in)
{
	int64_t off = in->op == IR_LD_PTR ? in->imm64 : 0;

	for (uint32_t k = 0; k < f->cse_count; k++) {
		CseEntry *e = f->cse + k;
		int same = same_operand(opt, f, e->src1, in->src1)
				&& same_operand(opt, f, e->src2, in->src2);
		int swapped = in->op == IR_MUL
				&& same_operand(opt, f, e->src1, in->src2)
				&& same_operand(opt, f, e->src2, in->src1);

		if (e->op == in->op && e->type == in->data_type && e->off == off
				&& (same || swapped))
			return e;
	}
	return NULL;
}

static void cse_add (OptFn *f, IRInstr *in)
{
	CseEntry *e;

	if (f->cse_count >= OPT_CSE_MAX) return;
	if (in->dst == in->src1 || in->dst == in->src2) return;
	e = f->cse + f->cse_count++;
	e->dst = in->dst;
	e->src1 = in->src1;
	e->src2 = in->src2;
	e->off = in->op == IR_LD_PTR ? in->imm64 : 0;
	e->op = in->op;
	e->type = in->data_type;
}

static void cse_replace (OptFn *f, IRInstr *in, const CseEntry *e)
{
	if (in->dst == e->dst) {
		kill_instr(in);
		return;
	}
	in->op = IR_MOVE;
	in->src1 = e->dst;
	in->src2 = NO_REG;
	in->imm64 = 0;
	in->data_type = f->fn->reg_types[in->dst];
}

static int cse_block (Optimizer *opt, OptFn *f, CfgBlock *blk)
{
	IRInstr *code = opt->ir->instrs + blk->start;
	int changed = 0;

	f->cse_count = 0;
	for (uint32_t i = 0; i < blk->count; i++) {
		IRInstr *in = code + i;
		int64_t k;

		if (in->op == IR_CALL || in->op == IR_CALL_IND || in->op == IR_STR_PTR
				|| in->op == IR_STR_GLOBAL || in->op == IR_STR_LOCAL)
			f->cse_count = 0;
		int cand = cse_cost[in->op] && in->dst != NO_REG && !reg_addressed(f->fn, in->dst)
				&& (in->src2 == NO_REG || in->op == IR_ADD || in->op == IR_MUL
				|| !reg_const(opt, f, in->src2, &k));

		CseEntry *e = cand ? cse_find(opt, f, in) : NULL;
		if (e && same_rep(f->fn, in->dst, e->dst)) {
			cse_replace(f, in, e);
			changed = 1;
			cand = 0;
		}

		if (in->dst != NO_REG) cse_kill(f, in->dst);
		if (cand) cse_add(f, in);
	}
	return changed;
}

int opt_cse (Optimizer *opt, OptFn *f)
{
	int changed = 0;

	for (uint32_t b = 0; b < f->block_count; b++)
		changed |= cse_block(opt, f, f->blocks + b);
	return changed;
}
