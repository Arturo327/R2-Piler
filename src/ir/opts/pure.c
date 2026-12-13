#include "ir/opts/common.h"
#include "ir/internal.h"

#include <string.h>

#define PURE_MAX_ARGS 8
#define PURE_MAX_DEPTH 256
#define PURE_STEPS 2000000u
#define PURE_MEMO_MAX 4096

typedef struct PMemo {
	uint32_t fn;
	uint32_t argc;
	uint64_t args[PURE_MAX_ARGS];
	uint64_t val;
} PMemo;

typedef struct Pure {
	IR *ir;
	Arena *a;
	uint8_t *pure;
	uint32_t *lpos;
	uint32_t *defs;
	uint32_t *def_at;
	uint32_t *blk;
	uint64_t *vals;
	uint32_t entry_end;
	PMemo *memo;
	uint32_t memo_n;
	uint32_t steps;
} Pure;

static int eval_alu (IRInstr *in, uint64_t *r)
{
	switch (in->op)
	{
	case IR_ADD: r[in->dst] = r[in->src1] + r[in->src2]; return 1;
	case IR_SUB: r[in->dst] = r[in->src1] - r[in->src2]; return 1;
	case IR_MUL: r[in->dst] = r[in->src1] * r[in->src2]; return 1;
	case IR_AND_A: r[in->dst] = r[in->src1] & r[in->src2]; return 1;
	case IR_OR_A: r[in->dst] = r[in->src1] | r[in->src2]; return 1;
	case IR_XOR: r[in->dst] = r[in->src1] ^ r[in->src2]; return 1;
	case IR_LS:
		if (r[in->src2] >= 64) return 0;
		r[in->dst] = r[in->src1] << r[in->src2];
		return 1;
	case IR_RS: {
		uint64_t s = r[in->src2];

		if (s >= 64) return 0;
		r[in->dst] = types[in->data_type].sign
				? (uint64_t)((int64_t)r[in->src1] >> s) : r[in->src1] >> s;
		return 1;
	}
	case IR_DIV: case IR_MOD: {
		int sign = types[in->data_type].sign;
		int64_t sa = (int64_t)r[in->src1];
		int64_t sb = (int64_t)r[in->src2];

		if (!r[in->src2] || (sign && sb == -1)) return 0;
		if (sign) r[in->dst] = (uint64_t)(in->op == IR_DIV ? sa / sb : sa % sb);
		else r[in->dst] = in->op == IR_DIV
				? r[in->src1] / r[in->src2] : r[in->src1] % r[in->src2];
		return 1;
	}
	default:
		return 0;
	}
}

static int eval_cmp (IRInstr *in, uint64_t *r)
{
	int sign = types[in->data_type].sign;

	switch (in->op) {
	case IR_EQ: case IR_NE: case IR_GT: case IR_GE: case IR_LT: case IR_LE:
		break;
	default:
		return 0;
	}
	uint64_t a = r[in->src1];
	uint64_t b = r[in->src2];
	int lt = sign ? (int64_t)a < (int64_t)b : a < b;
	switch (in->op)
	{
	case IR_EQ: r[in->dst] = a == b; return 1;
	case IR_NE: r[in->dst] = a != b; return 1;
	case IR_LT: r[in->dst] = lt; return 1;
	case IR_GE: r[in->dst] = !lt; return 1;
	case IR_GT: r[in->dst] = !lt && a != b; return 1;
	case IR_LE: r[in->dst] = lt || a == b; return 1;
	default: return 0;
	}
}

static int eval_un (IRInstr *in, uint64_t *r)
{
	switch (in->op)
	{
	case IR_NEG: r[in->dst] = 0 - r[in->src1]; return 1;
	case IR_NOT_A: r[in->dst] = ~r[in->src1]; return 1;
	case IR_NOT_L: r[in->dst] = r[in->src1] == 0; return 1;
	default: return 0;
	}
}

static int memo_get (Pure *p, uint32_t fi, uint32_t argc, const uint64_t *args, uint64_t *out)
{
	for (uint32_t i = 0; i < p->memo_n; i++) {
		PMemo *m = p->memo + i;

		if (m->fn != fi || m->argc != argc) continue;
		if (memcmp(m->args, args, (size_t)argc * sizeof(uint64_t))) continue;
		*out = m->val;
		return 1;
	}
	return 0;
}

static void memo_put (Pure *p, uint32_t fi, uint32_t argc, const uint64_t *args, uint64_t val)
{
	if (p->memo_n >= PURE_MEMO_MAX) return;
	PMemo *m = p->memo + p->memo_n++;
	m->fn = fi;
	m->argc = argc;
	m->val = val;
	memcpy(m->args, args, (size_t)argc * sizeof(uint64_t));
}

static int pure_eval (Pure *p, uint32_t fi, const uint64_t *args,
		uint32_t argc, uint32_t depth, uint64_t *out);

static int pure_eval_call (Pure *p, IRInstr *in, const uint64_t *callargs,
		uint64_t *r, uint32_t depth)
{
	uint64_t v;

	if (in->argc > PURE_MAX_ARGS || in->target >= p->ir->fn_count
			|| !p->pure[in->target]) return 0;
	if (!pure_eval(p, in->target, callargs, in->argc, depth + 1, &v)) return 0;
	if (in->dst != NO_REG) r[in->dst] = v;
	return 1;
}

static int pure_eval (Pure *p, uint32_t fi, const uint64_t *args,
		uint32_t argc, uint32_t depth, uint64_t *out)
{
	IRFn *fn = p->ir->fns + fi;
	uint64_t callargs[PURE_MAX_ARGS];

	if (depth > PURE_MAX_DEPTH || argc > PURE_MAX_ARGS) return 0;
	if (memo_get(p, fi, argc, args, out)) return 1;
	uint64_t *r = arena_alloc(p->a, (size_t)fn->reg_count * sizeof(uint64_t));
	memset(r, 0, (size_t)fn->reg_count * sizeof(uint64_t));
	memset(callargs, 0, sizeof(callargs));
	uint32_t pc = fn->start;
	uint32_t end = fn->start + fn->count;
	while (pc < end && p->steps) {
		IRInstr *in = p->ir->instrs + pc;

		p->steps--;
		if (eval_alu(in, r) || eval_cmp(in, r) || eval_un(in, r)) {
			pc++;
			continue;
		}
		switch (in->op) {
		case IR_NOP: case IR_LABEL: pc++; break;
		case IR_CONST: r[in->dst] = (uint64_t)in->imm64; pc++; break;
		case IR_PARAM:
			if (in->target >= argc) return 0;
			r[in->dst] = args[in->target]; pc++; break;
		case IR_MOVE: case IR_EXTEND: r[in->dst] = r[in->src1]; pc++; break;
		case IR_SELECT: r[in->dst] = r[in->cond] ? r[in->src1] : r[in->src2]; pc++; break;
		case IR_ARG:
			if (in->target >= PURE_MAX_ARGS) return 0;
			callargs[in->target] = r[in->src1]; pc++; break;
		case IR_JMP: pc = p->lpos[in->target]; break;
		case IR_JZ: pc = r[in->src1] ? pc + 1 : p->lpos[in->target]; break;
		case IR_JNZ: pc = r[in->src1] ? p->lpos[in->target] : pc + 1; break;
		case IR_CALL:
			if (!pure_eval_call(p, in, callargs, r, depth)) return 0;
			pc++;
			break;
		case IR_RET:
			*out = in->src1 != NO_REG ? r[in->src1] : 0;
			memo_put(p, fi, argc, args, *out);
			return 1;
		default:
			return 0;
		}
	}
	return 0;
}

static int eval_op (uint8_t op)
{
	switch (op) {
	case IR_NOP: case IR_CONST: case IR_PARAM: case IR_MOVE: case IR_EXTEND:
	case IR_SELECT: case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV:
	case IR_MOD: case IR_AND_A: case IR_OR_A: case IR_XOR: case IR_RS:
	case IR_LS: case IR_NEG: case IR_NOT_A: case IR_NOT_L: case IR_EQ:
	case IR_NE: case IR_GT: case IR_GE: case IR_LT: case IR_LE:
	case IR_LABEL: case IR_JMP: case IR_JZ: case IR_JNZ: case IR_ARG:
	case IR_RET:
		return 1;
	default:
		return 0;
	}
}

static int body_pure (Pure *p, uint32_t idx)
{
	IRFn *fn = p->ir->fns + idx;

	for (uint32_t j = 0; j < fn->count; j++) {
		IRInstr *in = p->ir->instrs + fn->start + j;

		if (in->op == IR_CALL) {
			if (in->target >= p->ir->fn_count || !p->pure[in->target]) return 0;
		} else if (!eval_op(in->op)) return 0;
	}
	return 1;
}

static int fn_candidate (IR *ir, uint32_t idx)
{
	IRFn *fn = ir->fns + idx;

	if (fn->is_extern || idx == ir->init_fn) return 0;
	if (types[fn->ret_type].size != 8) return 0;
	if (type_is_float(fn->ret_type)) return 0;
	if (fn->param_count > PURE_MAX_ARGS) return 0;
	for (uint32_t r = 0; r < fn->reg_count; r++)
		if (types[fn->reg_types[r]].size != 8
				|| type_is_float(fn->reg_types[r])) return 0;
	return 1;
}

static void mark_pure (Pure *p)
{
	int changed = 1;

	for (uint32_t i = 0; i < p->ir->fn_count; i++)
		p->pure[i] = (uint8_t)fn_candidate(p->ir, i);
	while (changed) {
		changed = 0;
		for (uint32_t i = 0; i < p->ir->fn_count; i++) {
			if (!p->pure[i] || body_pure(p, i)) continue;
			p->pure[i] = 0;
			changed = 1;
		}
	}
}

static void build_lpos (Pure *p)
{
	for (uint32_t i = 0; i <= p->ir->label_count; i++) p->lpos[i] = UINT32_MAX;
	for (uint32_t i = 0; i < p->ir->instr_count; i++) {
		IRInstr *in = p->ir->instrs + i;

		if (in->op == IR_LABEL && in->target <= p->ir->label_count)
			p->lpos[in->target] = i;
	}
}

static int starts_block (IRInstr *prev, IRInstr *cur)
{
	if (prev->op == IR_JMP || prev->op == IR_JZ || prev->op == IR_JNZ
			|| prev->op == IR_RET || prev->op == IR_JMP_TBL) return 1;
	return cur->op == IR_LABEL;
}

static void build_info (Pure *p, IRFn *fn)
{
	uint32_t start = fn->start;

	p->entry_end = cfg_entry_len(p->ir, fn) + fn->start;
	memset(p->defs, 0, (size_t)fn->reg_count * sizeof(uint32_t));
	for (uint32_t j = 0; j < fn->count; j++) {
		IRInstr *in = p->ir->instrs + fn->start + j;

		if (j && starts_block(in - 1, in)) start = fn->start + j;
		p->blk[fn->start + j] = start;
		if (in->op == IR_NOP || in->dst == NO_REG) continue;
		p->defs[in->dst]++;
		p->def_at[in->dst] = fn->start + j;
	}
}

static int const_expr (Pure *p, uint32_t reg, uint32_t blk, uint32_t depth)
{
	if (depth > 8 || p->defs[reg] != 1) return 0;
	uint32_t at = p->def_at[reg];
	if (p->blk[at] != blk && at >= p->entry_end) return 0;
	IRInstr *def = p->ir->instrs + at;
	if (def->op == IR_CONST) {
		p->vals[reg] = (uint64_t)def->imm64;
		return 1;
	}
	if (def->src1 != NO_REG && !const_expr(p, def->src1, blk, depth + 1)) return 0;
	if (def->src2 != NO_REG && !const_expr(p, def->src2, blk, depth + 1)) return 0;
	if (def->op == IR_MOVE || def->op == IR_EXTEND) {
		p->vals[reg] = p->vals[def->src1];
		return 1;
	}
	return eval_alu(def, p->vals) || eval_cmp(def, p->vals)
			|| eval_un(def, p->vals);
}

static int gather_args (Pure *p, IRFn *fn, uint32_t j, uint32_t argc, uint64_t *args)
{
	IRInstr *code = p->ir->instrs + fn->start;
	uint32_t blk = p->blk[fn->start + j];
	uint32_t k = j;
	uint32_t got = 0;

	while (got < argc) {
		IRInstr *a;

		if (!k) return 0;
		a = code + (--k);
		if (a->op == IR_NOP) continue;
		if (a->op != IR_ARG || a->target >= argc) return 0;
		if (!const_expr(p, a->src1, blk, 0)) return 0;
		args[a->target] = p->vals[a->src1];
		got++;
	}
	return 1;
}

static int fold_site (Pure *p, IRFn *fn, uint32_t j)
{
	IRInstr *call = p->ir->instrs + fn->start + j;
	uint32_t argc = call->argc;
	uint64_t args[PURE_MAX_ARGS];
	uint64_t val;

	if (call->dst == NO_REG || argc > PURE_MAX_ARGS) return 0;
	if (!gather_args(p, fn, j, argc, args)) return 0;
	if (!pure_eval(p, call->target, args, argc, 0, &val)) return 0;
	call->op = IR_CONST;
	call->imm64 = (int64_t)val;
	call->src1 = NO_REG;
	call->src2 = NO_REG;
	call->argc = 0;
	call->data_type = fn->reg_types[call->dst];
	for (uint32_t k = j; k-- > 0 && argc > 0;) {
		IRInstr *a = p->ir->instrs + fn->start + k;

		if (a->op == IR_NOP) continue;
		if (a->op != IR_ARG) break;
		kill_instr(a);
		argc--;
	}
	return 1;
}

static int fold_fn (Pure *p, uint32_t idx)
{
	IRFn *fn = p->ir->fns + idx;
	int changed = 0;

	build_info(p, fn);
	for (uint32_t j = 0; j < fn->count; j++) {
		IRInstr *call = p->ir->instrs + fn->start + j;

		if (call->op != IR_CALL || call->target >= p->ir->fn_count) continue;
		if (!p->pure[call->target]) continue;
		changed |= fold_site(p, fn, j);
	}
	return changed;
}

int fold_pure_calls (IR *ir, Arena *a)
{
	ArenaMark mark = arena_mark(a);
	uint32_t max_regs = 1;
	uint32_t max_instrs = 1;
	Pure p = { .ir = ir, .a = a, .steps = PURE_STEPS };
	int changed = 0;

	for (uint32_t i = 0; i < ir->fn_count; i++) {
		if (ir->fns[i].reg_count > max_regs) max_regs = ir->fns[i].reg_count;
		if (ir->fns[i].count > max_instrs) max_instrs = ir->fns[i].count;
	}
	p.pure = arena_alloc(a, ir->fn_count);
	p.lpos = arena_alloc(a, ((size_t)ir->label_count + 1) * sizeof(uint32_t));
	p.defs = arena_alloc(a, (size_t)max_regs * sizeof(uint32_t));
	p.def_at = arena_alloc(a, (size_t)max_regs * sizeof(uint32_t));
	p.blk = arena_alloc(a, (size_t)max_instrs * sizeof(uint32_t));
	p.vals = arena_alloc(a, (size_t)max_regs * sizeof(uint64_t));
	p.memo = arena_alloc(a, PURE_MEMO_MAX * sizeof(PMemo));
	p.memo_n = 0;
	build_lpos(&p);
	mark_pure(&p);
	for (uint32_t i = 0; i < ir->fn_count; i++) {
		if (ir->fns[i].is_extern) continue;
		changed |= fold_fn(&p, i);
	}
	arena_release(a, &mark);
	return changed;
}
