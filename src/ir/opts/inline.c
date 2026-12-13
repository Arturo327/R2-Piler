#include "ir/opts/common.h"
#include "ir/internal.h"

#include <string.h>

#define INLINE_MAX_INSTRS 24
#define INLINE_MAX_DEPTH 5
#define INLINE_MAX_NODES 32
#define INLINE_LIVE_BUDGET 24

typedef struct Inliner {
	IR *ir;
	Arena *arena;
	IRFn *fns;
	IRInstr *src;
	IRInstr *out;
	uint8_t *elig;
	uint8_t *recursive;
	uint8_t *addressed;
	TypeId *types;
	uint32_t **live_at;
	uint32_t *peak;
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
	uint32_t fn;
	uint32_t live;
	uint8_t depth;
} Site;

typedef struct CallSite {
	uint32_t hi;
	uint32_t live;
	uint8_t depth;
} CallSite;

static uint32_t inl_body (Inliner *n, const Site *s, IRInstr *c, int last);
static int inl_call (Inliner *n, IRInstr *call, const CallSite *cs);
static void inl_site (Inliner *n, IRInstr *call, const uint32_t *args, const CallSite *cs);

static IRInstr inl_instr (uint8_t op, uint32_t dst, uint32_t src, TypeId type)
{
	IRInstr i = { .dst = dst, .src1 = src, .src2 = NO_REG };

	i.op = op;
	i.data_type = type;
	return i;
}

static void push_callees (Inliner *n, uint32_t fn, uint32_t *stack, uint32_t *top)
{
	IRFn *f = n->fns + fn;

	for (uint32_t j = 0; j < f->count; j++) {
		IRInstr *in = n->src + f->start + j;

		if (in->op == IR_CALL && in->target < n->ir->fn_count)
			stack[(*top)++] = in->target;
	}
}

static int reaches_self (Inliner *n, uint32_t from, uint32_t *work, uint8_t *seen)
{
	uint32_t top = 0;

	memset(seen, 0, n->ir->fn_count);
	push_callees(n, from, work, &top);
	while (top) {
		uint32_t j = work[--top];

		if (j == from) return 1;
		if (seen[j]) continue;
		seen[j] = 1;
		push_callees(n, j, work, &top);
	}
	return 0;
}

static void mark_recursive (Inliner *n)
{
	uint32_t *work = arena_alloc(n->arena, sizeof(uint32_t) * (n->ir->instr_count + 1));
	uint8_t *seen = arena_alloc(n->arena, n->ir->fn_count ? n->ir->fn_count : 1);

	for (uint32_t i = 0; i < n->ir->fn_count; i++)
		n->recursive[i] = (uint8_t)reaches_self(n, i, work, seen);
}

static uint32_t live_count (const uint64_t *bits, uint32_t words)
{
	uint32_t c = 0;

	for (uint32_t w = 0; w < words; w++)
		c += (uint32_t)__builtin_popcountll(bits[w]);
	return c;
}

static void scan_live (Inliner *n, uint32_t idx, Cfg *cfg, uint32_t words)
{
	IRFn *fn = n->fns + idx;
	uint64_t *tmp = arena_alloc(n->arena, (size_t)words * sizeof(uint64_t));

	n->peak[idx] = 0;
	for (uint32_t b = 0; b < cfg->block_count; b++) {
		CfgBlock *blk = cfg->blocks + b;
		uint32_t base = blk->start - fn->start;

		memcpy(tmp, blk->live_in, (size_t)words * sizeof(uint64_t));
		for (uint32_t j = 0; j < blk->count; j++) {
			uint32_t c = live_count(tmp, words);

			n->live_at[idx][base + j] = c;
			if (c > n->peak[idx]) n->peak[idx] = c;
			cfg_live_step_full(n->ir->instrs + blk->start + j, tmp);
		}
	}
}

static void measure_live (Inliner *n, uint32_t idx)
{
	IRFn *fn = n->fns + idx;
	Cfg cfg = {0};
	uint32_t count = fn->count ? fn->count : 1;
	uint32_t words = (fn->reg_count + 63) >> 6;

	n->live_at[idx] = arena_alloc(n->arena, (size_t)count * sizeof(uint32_t));
	n->peak[idx] = 0;
	if (!words) return;
	cfg_label_span(n->ir, fn, &cfg.lbase, &cfg.lcount);

	uint32_t labels = cfg.lcount ? cfg.lcount : 1;
	cfg.blocks = arena_alloc(n->arena, (size_t)count * sizeof(CfgBlock));
	cfg.lmap = arena_alloc(n->arena, (size_t)labels * sizeof(uint32_t));
	cfg.lrefs = arena_alloc(n->arena, (size_t)labels * sizeof(uint32_t));
	memset(cfg.lmap, 0xFF, (size_t)labels * sizeof(uint32_t));

	cfg.work = NULL;
	cfg.block_count = 0;
	cfg_fill_blocks(n->arena, n->ir, fn, cfg.blocks, &cfg.block_count);
	cfg_build_lmap(n->ir, &cfg);
	cfg_build_edges(n->ir, &cfg);

	uint64_t *live = arena_alloc(n->arena, (size_t)cfg.block_count * words * sizeof(uint64_t));
	uint64_t *tmp = arena_alloc(n->arena, (size_t)words * sizeof(uint64_t));
	cfg_live_solve_full(n->ir, &cfg, live, tmp, words);
	scan_live(n, idx, &cfg, words);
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
		uint32_t pos = (uint32_t)(c - (n->src + n->fns[s->fn].start));
		uint32_t hi = c + 1 < s->src_end && c[1].op == IR_RETHI ? c[1].dst : NO_REG;
		CallSite cs = { .hi = hi,
			.live = s->live + n->live_at[s->fn][pos], .depth = s->depth + 1 };

		if (ic.dst != NO_REG) ic.dst += s->base;
		if (hi != NO_REG) hi += s->base;
		cs.hi = hi;
		if (inl_call(n, &ic, &cs)) return hi != NO_REG ? 2 : 1;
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

static void inl_site (Inliner *n, IRInstr *call, const uint32_t *args, const CallSite *cs)
{
	IRFn *callee = n->fns + call->target;
	Site s = {
		.base = n->regs, .dst = call->dst, .args = args, .hi = cs->hi,
		.fn = call->target, .live = cs->live, .depth = cs->depth,
		.src_end = n->src + callee->start + callee->count
	};
	IRInstr end = inl_instr(IR_LABEL, NO_REG, NO_REG, TYPE_VOID);
	uint32_t hi_label = cs->hi;
	uint32_t span = 0;

	label_span(n, callee, &s.llo, &hi_label);
	if (s.llo <= hi_label) span = hi_label - s.llo + 1;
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

static int inl_call (Inliner *n, IRInstr *call, const CallSite *cs)
{
	IRFn *callee = n->fns + call->target;
	uint32_t argc = call->argc;
	uint32_t *args;
	IRInstr *first;

	if (!n->budget || cs->depth > INLINE_MAX_DEPTH) return 0;
	if (n->recursive[call->target] && cs->live + n->peak[call->target] > INLINE_LIVE_BUDGET)
		return 0;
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

		inl_site(n, call, args, cs);
		IRDInline inl = { .caller = n->cur_fn, .callee = call->target,
			.start = start, .end = n->count, .line = call->line, .file = 0 };

		debug_add_inline(n->ir, &inl);
	} else {
		inl_site(n, call, args, cs);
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

static int inl_one (Inliner *n, uint32_t idx, IRInstr *in, uint32_t *map, uint32_t j)
{
	IRFn *fn = n->ir->fns + idx;
	IRFn *old = n->fns + idx;
	uint32_t hi;
	uint32_t argc;
	CallSite cs;

	if (in->op != IR_CALL || !n->elig[in->target]) return -1;
	hi = j + 1 < old->count && in[1].op == IR_RETHI ? in[1].dst : NO_REG;
	argc = in->argc;
	cs = (CallSite){ .hi = hi, .live = n->live_at[idx][j], .depth = 0 };
	if (!inl_call(n, in, &cs)) return -1;
	if (map) {
		uint32_t k = argc <= j ? j - argc : 0;

		for (; k <= j; k++) map[k] = n->count - fn->start;
		if (hi != NO_REG && j + 1 < old->count)
			map[j + 1] = n->count - fn->start;
	}
	return hi != NO_REG;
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
		int extra;

		if (map) map[j] = n->count - fn->start;
		extra = inl_one(n, idx, in, map, j);
		if (extra >= 0) {
			j += (uint32_t)extra;
			continue;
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
	n.recursive = arena_alloc(a, ir->fn_count);
	mark_recursive(&n);
	n.live_at = arena_alloc(a, ir->fn_count * sizeof(uint32_t *));
	n.peak = arena_alloc(a, ir->fn_count * sizeof(uint32_t));
	for (uint32_t i = 0; i < ir->fn_count; i++)
		measure_live(&n, i);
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
