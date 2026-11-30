#include "ir/opts/common.h"
#include "ir/internal.h"

#include <string.h>

#define INLINE_MAX_INSTRS 24
#define INLINE_MAX_DEPTH 5
#define INLINE_MAX_NODES 32

typedef struct Inliner {
	IR *ir;
	Arena *arena;
	IRFn *fns;
	IRInstr *src;
	IRInstr *out;
	uint8_t *elig;
	uint8_t *addressed;
	TypeId *types;
	uint32_t max_regs;
	uint32_t budget;
	uint32_t reg_cap;
	uint32_t out_cap;
	uint32_t count;
	uint32_t regs;
	uint32_t cur_fn;
} Inliner;

typedef struct Site {
	const uint32_t *args;
	IRInstr *src_end;
	uint32_t base;
	uint32_t lbase;
	uint32_t llo;
	uint32_t end;
	uint32_t dst;
	uint32_t hi;
	uint8_t depth;
} Site;

static uint32_t inl_body (Inliner *n, const Site *s, IRInstr *c, int last);
static int inl_call (Inliner *n, IRInstr *call, uint32_t hi, uint32_t depth);
static void inl_site (Inliner *n, IRInstr *call, const uint32_t *args, uint32_t hi, uint32_t depth);

static IRInstr inl_instr (uint8_t op, uint32_t dst, uint32_t src, TypeId type)
{
	IRInstr i = { .dst = dst, .src1 = src, .src2 = NO_REG };

	i.op = op;
	i.data_type = type;
	return i;
}

static void mark_eligible (Inliner *n)
{
	for (uint32_t i = 0; i < n->ir->fn_count; i++) {
		IRFn *fn = n->fns + i;
		int ok = i != n->ir->init_fn && !fn->is_extern
				&& fn->count <= INLINE_MAX_INSTRS;

		for (uint32_t j = 0; ok && j < fn->count; j++) {
			uint8_t op = n->src[fn->start + j].op;
			ok = op != IR_JMP_TBL;
		}
		n->elig[i] = (uint8_t)ok;
	}
}

static void inl_measure (Inliner *n, IRFn *fn, uint32_t *instrs, uint32_t *regs)
{
	*instrs = fn->count + INLINE_MAX_NODES * (INLINE_MAX_INSTRS + 3);
	*regs = fn->reg_count + INLINE_MAX_NODES * n->max_regs;
}

static int args_ok (IRInstr *first, uint32_t argc)
{
	for (uint32_t k = 0; k < argc; k++)
		if (first[k].op != IR_ARG || first[k].target != k) return 0;
	return 1;
}

static uint32_t count_sites (Inliner *n)
{
	uint32_t sites = 0;

	for (uint32_t i = 0; i < n->ir->fn_count; i++) {
		IRFn *fn = n->fns + i;

		for (uint32_t j = 0; j < fn->count; j++) {
			IRInstr *in = n->src + fn->start + j;

			if (in->op != IR_CALL || !n->elig[in->target]) continue;
			if (j < in->argc) continue;
			if (args_ok(n->src + fn->start + j - in->argc, in->argc)) sites++;
		}
	}
	return sites;
}

static void label_span (Inliner *n, IRFn *fn, uint32_t *lo, uint32_t *hi)
{
	*lo = UINT32_MAX;
	*hi = 0;
	for (uint32_t j = 0; j < fn->count; j++) {
		IRInstr *c = n->src + fn->start + j;

		if (c->op < IR_LABEL || c->op > IR_JNZ) continue;
		if (c->target < *lo) *lo = c->target;
		if (c->target > *hi) *hi = c->target;
	}
}

static void inl_ret (Inliner *n, const Site *s, IRInstr *c, int last)
{
	IRInstr j;

	if (c->src1 != NO_REG && s->dst != NO_REG)
		n->out[n->count++] = inl_instr(IR_MOVE, s->dst, s->base + c->src1, c->data_type);
	if (c->src2 != NO_REG && s->hi != NO_REG)
		n->out[n->count++] = inl_instr(IR_MOVE, s->hi, s->base + c->src2, c->data_type);
	if (last) return;
	j = inl_instr(IR_JMP, NO_REG, NO_REG, TYPE_VOID);
	j.target = s->end;
	n->out[n->count++] = j;
}

static uint32_t inl_body (Inliner *n, const Site *s, IRInstr *c, int last)
{
	IRInstr o = *c;

	if (c->op == IR_RET) {
		inl_ret(n, s, c, last);
		return 1;
	}
	if (c->op == IR_PARAM) {
		n->out[n->count++] = inl_instr(IR_MOVE, s->base + c->dst,
				s->args[c->target], c->data_type);
		return 1;
	}
	if (c->op == IR_CALL && s->depth < INLINE_MAX_DEPTH && n->elig[c->target]) {
		IRInstr ic = *c;
		uint32_t hi = c + 1 < s->src_end && c[1].op == IR_RETHI ? c[1].dst : NO_REG;

		if (ic.dst != NO_REG) ic.dst += s->base;
		if (hi != NO_REG) hi += s->base;
		if (inl_call(n, &ic, hi, s->depth + 1)) return hi != NO_REG ? 2 : 1;
	}

	if (o.dst != NO_REG) o.dst += s->base;
	uint32_t *src[3];
	int m = get_srcs(&o, src);
	for (int k = 0; k < m; k++)
		*src[k] += s->base;

	if (o.op >= IR_LABEL && o.op <= IR_JNZ)
		o.target = s->lbase + o.target - s->llo;
	n->out[n->count++] = o;
	return 1;
}

static void inl_site (Inliner *n, IRInstr *call, const uint32_t *args, uint32_t hi, uint32_t depth)
{
	IRFn *callee = n->fns + call->target;
	Site s = { .base = n->regs, .dst = call->dst, .args = args, .hi = hi,
		.depth = (uint8_t)depth, .src_end = n->src + callee->start + callee->count };
	IRInstr end = inl_instr(IR_LABEL, NO_REG, NO_REG, TYPE_VOID);

	uint32_t span = 0;

	label_span(n, callee, &s.llo, &hi);
	if (s.llo <= hi) span = hi - s.llo + 1;
	s.lbase = n->ir->label_count;
	s.end = s.lbase + span;

	n->ir->label_count = s.end + 1;
	if (callee->reg_count)
		memcpy(n->types + n->regs, callee->reg_types, callee->reg_count * sizeof(TypeId));
	for (uint32_t r = 0; r < callee->reg_count; r++)
		n->addressed[n->regs + r] = (uint8_t)reg_addressed(callee, r);

	n->regs += callee->reg_count;
	uint32_t j = 0;
	while (j < callee->count) {
		IRInstr *c = n->src + callee->start + j;

		j += inl_body(n, &s, c, j + 1 == callee->count);
	}
	end.target = s.end;
	n->out[n->count++] = end;
}

static int inl_call (Inliner *n, IRInstr *call, uint32_t hi, uint32_t depth)
{
	IRFn *callee = n->fns + call->target;
	uint32_t argc = call->argc;
	uint32_t *args;
	IRInstr *first;

	if (!n->budget || depth > INLINE_MAX_DEPTH) return 0;
	if (n->count + callee->count + 3 > n->out_cap) return 0;
	if (n->regs + callee->reg_count > n->reg_cap) return 0;
	if (n->count < argc) return 0;
	first = n->out + (n->count - argc);
	if (!args_ok(first, argc)) return 0;
	args = arena_alloc(n->arena, ((size_t)argc + 1u) * sizeof(uint32_t));
	for (uint32_t k = 0; k < argc; k++)
		args[k] = first[k].src1;

	n->count -= argc;
	n->budget--;
	if (n->ir->dwarf) {
		uint32_t start = n->count;

		inl_site(n, call, args, hi, depth);
		IRDInline inl = { .caller = n->cur_fn, .callee = call->target,
			.start = start, .end = n->count, .line = call->line, .file = 0 };

		debug_add_inline(n->ir, &inl);
	} else {
		inl_site(n, call, args, hi, depth);
	}
	return 1;
}

static void inl_prepare (Inliner *n, IRFn *old, uint32_t regs)
{
	n->types = old->reg_types;
	n->addressed = old->addressed;
	if (regs == old->reg_count) return;
	n->types = arena_alloc(n->arena, regs * sizeof(TypeId));
	n->addressed = arena_alloc(n->arena, regs);
	if (!old->reg_count) return;
	memcpy(n->types, old->reg_types, old->reg_count * sizeof(TypeId));
	if (old->addressed)
		memcpy(n->addressed, old->addressed, old->reg_count);
}

static void inl_fn (Inliner *n, uint32_t idx)
{
	IRFn *fn = n->ir->fns + idx;
	IRFn *old = n->fns + idx;
	uint32_t instrs;
	uint32_t regs;
	uint32_t *map = NULL;

	inl_measure(n, old, &instrs, &regs);
	inl_prepare(n, old, regs);
	n->regs = old->reg_count;
	n->reg_cap = regs;
	n->out_cap = n->count + instrs;
	n->budget = INLINE_MAX_NODES;
	if (n->ir->dwarf) {
		n->cur_fn = idx;
		map = arena_alloc(n->arena,
				((size_t)old->count + 1) * sizeof(uint32_t));
	}
	fn->start = n->count;
	for (uint32_t j = 0; j < old->count; j++) {
		IRInstr *in = n->src + old->start + j;

		if (map) map[j] = n->count - fn->start;
		if (in->op == IR_CALL && n->elig[in->target]) {
			uint32_t hi = j + 1 < old->count && in[1].op == IR_RETHI
					? in[1].dst : NO_REG;
			uint32_t argc = in->argc;

			if (inl_call(n, in, hi, 0)) {
				if (map) {
					uint32_t k = argc <= j ? j - argc : 0;

					for (; k <= j; k++) map[k] = n->count - fn->start;
					if (hi != NO_REG && j + 1 < old->count)
						map[j + 1] = n->count - fn->start;
				}
				j += hi != NO_REG;
				continue;
			}
		}
		n->out[n->count++] = *in;
	}
	if (map) {
		map[old->count] = n->count - fn->start;
		debug_remap_fn(n->ir, idx, map, old->count);
	}
	fn->count = n->count - fn->start;
	fn->reg_count = n->regs;
	fn->reg_types = n->types;
	fn->addressed = n->addressed;
}

int inline_ir (IR *ir, Arena *a)
{
	Inliner n = { .ir = ir, .arena = a, .src = ir->instrs };
	uint32_t total = 0, instrs, regs;

	n.fns = arena_alloc(a, ir->fn_count * sizeof(IRFn));
	memcpy(n.fns, ir->fns, ir->fn_count * sizeof(IRFn));
	n.elig = arena_alloc(a, ir->fn_count);
	mark_eligible(&n);
	for (uint32_t i = 0; i < ir->fn_count; i++)
		if (n.elig[i] && n.fns[i].reg_count > n.max_regs)
			n.max_regs = n.fns[i].reg_count;

	if (!count_sites(&n)) return 0;

	for (uint32_t i = 0; i < ir->fn_count; i++) {
		inl_measure(&n, n.fns + i, &instrs, &regs);
		total += instrs;
	}

	n.out = arena_alloc(a, (size_t)total * sizeof(IRInstr));
	for (uint32_t i = 0; i < ir->fn_count; i++)
		inl_fn(&n, i);
	ir->instrs = n.out;
	ir->instr_count = n.count;
	ir->instr_cap = total;
	return 1;
}
