#include "codegen/regalloc/common.h"

#include <string.h>

#define SHRINK_MAX_BLOCKS 256u

typedef struct Shrink {
	RegAlloc *ra;
	Arena *arena;

	uint32_t blocks;
	uint32_t words;

	uint64_t *dom;
	uint64_t *ndom;
	uint64_t **dom_row;
	uint64_t **ndom_row;
	uint64_t *touch;
	uint64_t *saved;

	uint32_t *first;
	uint32_t *adj;
	uint32_t *rfirst;
	uint32_t *radj;
	uint32_t *rcur;
	uint32_t *iters;
	uint32_t *order;
	const uint32_t *walk_first;
	const uint32_t *walk_adj;
	uint32_t *stack;
	uint32_t *stamp;

	uint8_t *reach;
	uint8_t *is_exit;
	uint8_t *cyclic;
	uint8_t *exit_ok;
} Shrink;

static uint32_t save_at (Shrink *s, uint32_t b);
static void build_reverse (Shrink *s);

static void touch_live (Shrink *s, uint32_t b, uint32_t p, const uint64_t *live)
{
	for (uint32_t w = 0; w < s->ra->words; w++) {
		uint64_t bits = live[w];

		while (bits) {
			uint32_t v = (w << 6) + (uint32_t)__builtin_ctzll(bits);
			int h = s->ra->regs[v].home[p];

			bits &= bits - 1;
			if (h >= 0 && (s->ra->ctx->arch->callee_mask >> h & 1))
				s->touch[b] |= 1ull << h;
		}
	}
}

static void touch_instr (Shrink *s, uint32_t b, uint32_t p, IRInstr *in)
{
	RegAlloc *ra = s->ra;
	uint32_t *src[3];
	int n = get_srcs(in, src);

	if (in->dst != NO_REG) {
		int h = ra->regs[in->dst].home[p];

		if (h >= 0 && (ra->ctx->arch->callee_mask >> h & 1))
			s->touch[b] |= 1ull << h;
	}
	for (int k = 0; k < n; k++) {
		int h = ra->regs[*src[k]].home[p];

		if (h >= 0 && (ra->ctx->arch->callee_mask >> h & 1))
			s->touch[b] |= 1ull << h;
	}
}

static void touch_instrs (Shrink *s)
{
	RegAlloc *ra = s->ra;

	for (uint32_t b = 0; b < s->blocks; b++) {
		CfgBlock *blk = ra->cfg.blocks + b;
		uint32_t p = ra->ctx->ins_block[blk->start - ra->fn->start];

		if (!s->reach[b]) continue;
		for (uint32_t i = 0; i < blk->count; i++)
			touch_instr(s, b, p, ra->ir->instrs + blk->start + i);
		touch_live(s, b, p, blk->live_in);
		cfg_live_out(&ra->cfg, b, ra->tmp, ra->words);
		touch_live(s, b, p, ra->tmp);
	}
}

static void touch_edge_live (Shrink *s, uint32_t b, uint32_t ps, uint32_t pt, const uint64_t *live)
{
	for (uint32_t w = 0; w < s->ra->words; w++) {
		uint64_t bits = live[w];

		while (bits) {
			uint32_t v = (w << 6) + (uint32_t)__builtin_ctzll(bits);
			int hs = s->ra->regs[v].home[ps];
			int ht = s->ra->regs[v].home[pt];

			bits &= bits - 1;
			if (hs != VR_NO_HOME && ht != hs && ht >= 0 &&
					(s->ra->ctx->arch->callee_mask >> ht & 1))
				s->touch[b] |= 1ull << ht;
		}
	}
}

static void touch_edges (Shrink *s)
{
	RegAlloc *ra = s->ra;

	for (uint32_t b = 0; b < s->blocks; b++) {
		CfgBlock *blk = ra->cfg.blocks + b;
		uint32_t ps = ra->ctx->ins_block[blk->start - ra->fn->start];

		if (!s->reach[b]) continue;
		for (uint32_t k = 0; k < blk->succ_count; k++) {
			CfgBlock *dst = ra->cfg.blocks + blk->succ[k];
			uint32_t pt = ra->ctx->ins_block[dst->start - ra->fn->start];

			touch_edge_live(s, b, ps, pt, dst->live_in);
		}
	}
}

static void mark_exits (Shrink *s)
{
	RegAlloc *ra = s->ra;

	for (uint32_t b = 0; b < s->blocks; b++) {
		CfgBlock *blk = ra->cfg.blocks + b;

		if (!s->reach[b]) continue;
		for (uint32_t i = 0; i < blk->count; i++) {
			IRInstr *in = ra->ir->instrs + blk->start + i;
			int tail = in->op == IR_CALL && cg_is_tail_call(ra->ir, ra->fn, ra->regs, ra->ctx, in);

			if (in->op == IR_RET || tail) {
				s->is_exit[b] = 1;
				break;
			}
		}
	}
}

static void build_adj (Shrink *s)
{
	RegAlloc *ra = s->ra;
	uint32_t n = 0;

	for (uint32_t b = 0; b < s->blocks; b++)
		n += ra->cfg.blocks[b].succ_count;
	s->first = arena_alloc(s->arena, (size_t)(s->blocks + 1) * sizeof(uint32_t));
	s->adj = arena_alloc(s->arena, (size_t)(n ? n : 1) * sizeof(uint32_t));
	s->first[0] = 0;
	for (uint32_t b = 0; b < s->blocks; b++) {
		CfgBlock *blk = ra->cfg.blocks + b;

		for (uint32_t k = 0; k < blk->succ_count; k++)
			s->adj[s->first[b] + k] = blk->succ[k];
		s->first[b + 1] = s->first[b] + blk->succ_count;
	}
	build_reverse(s);
}

static void build_reverse (Shrink *s)
{
	uint32_t blocks = s->blocks;
	uint32_t edges = s->first[blocks];

	s->rfirst = arena_alloc(s->arena, (size_t)(blocks + 1) * sizeof(uint32_t));
	s->radj = arena_alloc(s->arena, (size_t)(edges ? edges : 1) * sizeof(uint32_t));
	s->rcur = arena_alloc(s->arena, (size_t)blocks * sizeof(uint32_t));
	memset(s->rfirst, 0, (size_t)(blocks + 1) * sizeof(uint32_t));
	for (uint32_t b = 0; b < blocks; b++) {
		for (uint32_t e = s->first[b]; e < s->first[b + 1]; e++)
			s->rfirst[s->adj[e] + 1]++;
	}
	for (uint32_t b = 0; b < blocks; b++)
		s->rfirst[b + 1] += s->rfirst[b];
	memcpy(s->rcur, s->rfirst, (size_t)blocks * sizeof(uint32_t));
	for (uint32_t b = 0; b < blocks; b++) {
		for (uint32_t e = s->first[b]; e < s->first[b + 1]; e++)
			s->radj[s->rcur[s->adj[e]]++] = b;
	}
}

static void mark_reach (Shrink *s)
{
	uint32_t sp = 0;

	memset(s->reach, 0, s->blocks);
	s->reach[0] = 1;
	s->stack[sp++] = 0;
	while (sp) {
		uint32_t u = s->stack[--sp];

		for (uint32_t e = s->first[u]; e < s->first[u + 1]; e++) {
			uint32_t v = s->adj[e];

			if (s->reach[v]) continue;
			s->reach[v] = 1;
			s->stack[sp++] = v;
		}
	}
}

static uint32_t block_depth (Shrink *s, uint32_t b)
{
	const uint64_t *row = s->dom_row[b];
	uint32_t depth = 0;

	for (uint32_t w = 0; w < s->words; w++)
		depth += (uint32_t)__builtin_popcountll(row[w]);
	return depth;
}
static uint32_t dfs_walk (Shrink *s, uint32_t root, uint32_t mark, int post)
{
	uint32_t sp = 0;
	uint32_t n = 0;

	s->stack[sp++] = root;
	s->stamp[root] = mark;
	s->iters[root] = s->walk_first[root];
	while (sp) {
		uint32_t u = s->stack[sp - 1];

		if (s->iters[u] == s->walk_first[u + 1]) {
			if (post) s->order[n++] = u;
			sp--;
			continue;
		}
		uint32_t v = s->walk_adj[s->iters[u]++];
		if (s->stamp[v]) continue;
		s->stamp[v] = mark;
		s->iters[v] = s->walk_first[v];
		s->stack[sp++] = v;
	}
	return n;
}

static void mark_cyclic (Shrink *s)
{
	uint32_t n = 0;

	memset(s->cyclic, 0, s->blocks);
	memset(s->stamp, 0, (size_t)s->blocks * sizeof(uint32_t));
	s->walk_first = s->first;
	s->walk_adj = s->adj;
	for (uint32_t b = 0; b < s->blocks; b++) {
		if (s->reach[b] && !s->stamp[b])
			n += dfs_walk(s, b, 1, 1);
	}

	memset(s->stamp, 0, (size_t)s->blocks * sizeof(uint32_t));
	s->walk_first = s->rfirst;
	s->walk_adj = s->radj;
	for (uint32_t i = n; i-- > 0;) {
		uint32_t root = s->order[i];
		uint32_t comp = i + 1;
		uint32_t count = 0;

		if (s->stamp[root]) continue;
		dfs_walk(s, root, comp, 0);
		for (uint32_t b = 0; b < s->blocks; b++)
			if (s->stamp[b] == comp) count++;
		for (uint32_t b = 0; b < s->blocks; b++)
			if (s->stamp[b] == comp) s->cyclic[b] = count > 1;
		if (count > 1) continue;
		for (uint32_t e = s->first[root]; e < s->first[root + 1]; e++)
			if (s->adj[e] == root) s->cyclic[root] = 1;
	}
}

static void mark_exits_ok (Shrink *s)
{
	for (uint32_t b = 0; b < s->blocks; b++) {
		uint32_t at = save_at(s, b);
		int ok = 1;

		if (!s->reach[b] || at == UINT32_MAX) {
			s->exit_ok[b] = 0;
			continue;
		}
		for (uint32_t e = 0; e < s->blocks; e++) {
			const CfgBlock *exit_blk = s->ra->cfg.blocks + e;
			const uint64_t *row;

			if (!s->is_exit[e] || !s->reach[e]) continue;
			if (exit_blk->start + exit_blk->count - 1 < at) continue;
			row = s->dom_row[e];
			if (!(row[b >> 6] >> (b & 63) & 1)) {
				ok = 0;
				break;
			}
		}
		s->exit_ok[b] = (uint8_t)ok;
	}
}

static void set_full (const Shrink *s, uint64_t *row)
{
	uint32_t left = s->blocks;

	for (uint32_t w = 0; w < s->words; w++) {
		row[w] = left >= 64 ? ~0ull : (1ull << left) - 1;
		left = left >= 64 ? left - 64 : 0;
	}
}

static void dom_init (Shrink *s)
{
	for (uint32_t b = 0; b < s->blocks; b++) {
		uint64_t *row = s->dom_row[b];

		if (s->reach[b]) set_full(s, row);
		else memset(row, 0, s->words * sizeof(uint64_t));
	}
	for (uint32_t w = 0; w < s->words; w++)
		s->dom[w] = 0;
	s->dom[0] = 1;
}

static int dom_step (Shrink *s)
{
	int changed = 0;
	for (uint32_t b = 0; b < s->blocks; b++) {
		uint64_t *row = s->ndom_row[b];
		if (s->reach[b]) set_full(s, row);
		else memset(row, 0, s->words * sizeof(uint64_t));
	}
	for (uint32_t p = 0; p < s->blocks; p++) {
		const uint64_t *src;
		if (!s->reach[p]) continue;
		src = s->dom_row[p];
		for (uint32_t e = s->first[p]; e < s->first[p + 1]; e++) {
			uint64_t *dst = s->ndom_row[s->adj[e]];
			for (uint32_t w = 0; w < s->words; w++)
				dst[w] &= src[w];
		}
	}
	for (uint32_t b = 0; b < s->blocks; b++) {
		if (!s->reach[b]) continue;
		s->ndom_row[b][b >> 6] |= 1ull << (b & 63);
	}
	for (uint32_t w = 0; w < s->words; w++)
		s->ndom[w] = 0;
	s->ndom[0] = 1;
	for (uint32_t b = 0; b < s->blocks; b++) {
		const uint64_t *a = s->dom_row[b];
		const uint64_t *c = s->ndom_row[b];
		for (uint32_t w = 0; w < s->words; w++)
			if (a[w] != c[w]) changed = 1;
	}
	uint64_t *old_dom = s->dom;
	uint64_t **old_rows = s->dom_row;
	s->dom = s->ndom;
	s->dom_row = s->ndom_row;
	s->ndom = old_dom;
	s->ndom_row = old_rows;
	return changed;
}

static uint32_t save_at (Shrink *s, uint32_t b)
{
	IR *ir = s->ra->ir;
	IRFn *fn = s->ra->fn;
	CfgBlock *blk = s->ra->cfg.blocks + b;

	if (b == 0) return 0;
	for (uint32_t i = 0; i < blk->count; i++)
		if (ir->instrs[blk->start + i].op != IR_LABEL)
			return blk->start + i - fn->start;
	return UINT32_MAX;
}

static uint32_t pick_save_block (Shrink *s, const uint64_t *common)
{
	uint32_t best = 0;
	uint32_t depth = block_depth(s, 0);

	for (uint32_t b = 1; b < s->blocks; b++) {
		if (!s->reach[b] || !(common[b >> 6] >> (b & 63) & 1)) continue;
		if (save_at(s, b) == UINT32_MAX) continue;
		if (s->cyclic[b] || !s->exit_ok[b]) continue;
		uint32_t d = block_depth(s, b);
		if (d > depth) {
			best = b;
			depth = d;
		}
	}
	return best;
}

static void plan_reg (Shrink *s, uint32_t r)
{
	uint64_t bit = 1ull << r;
	uint64_t *common = s->ndom;
	uint32_t touched = 0;

	set_full(s, common);
	for (uint32_t b = 0; b < s->blocks; b++) {
		const uint64_t *row = s->dom + (size_t)b * s->words;

		if (!s->reach[b] || !(s->touch[b] & bit)) continue;
		for (uint32_t w = 0; w < s->words; w++)
			common[w] &= row[w];
		touched = 1;
	}
	if (!touched) return;

	uint32_t b = pick_save_block(s, common);
	uint32_t at = save_at(s, b);

	s->ra->ctx->save_in[at] |= bit;
	for (uint32_t q = 0; q < s->blocks; q++) {
		const uint64_t *row = s->dom + (size_t)q * s->words;

		if (s->reach[q] && (row[b >> 6] >> (b & 63) & 1))
			s->saved[q] |= bit;
	}
}

static void mark_restore (Shrink *s)
{
	RegAlloc *ra = s->ra;
	IRFn *fn = ra->fn;

	for (uint32_t b = 0; b < s->blocks; b++) {
		CfgBlock *blk = ra->cfg.blocks + b;

		if (!s->reach[b] || !s->saved[b]) continue;
		for (uint32_t i = 0; i < blk->count; i++) {
			IRInstr *in = ra->ir->instrs + blk->start + i;
			int tail = in->op == IR_CALL && cg_is_tail_call(ra->ir, ra->fn, ra->regs, ra->ctx, in);

			if (in->op == IR_RET || tail)
				ra->ctx->restore_at[blk->start + i - fn->start] |= s->saved[b];
		}
	}
}

static int has_self_tail (RegAlloc *ra)
{
	uint32_t self = (uint32_t)(ra->fn - ra->ir->fns);

	for (uint32_t i = 0; i < ra->fn->count; i++) {
		IRInstr *in = ra->ir->instrs + ra->fn->start + i;

		if (in->op == IR_CALL && in->target == self &&
				cg_is_tail_call(ra->ir, ra->fn, ra->regs, ra->ctx, in))
			return 1;
	}
	return 0;
}

static void save_all (RegAlloc *ra)
{
	uint64_t mask = ra->ctx->callee_used;

	ra->ctx->save_in[0] = mask;
	for (uint32_t i = 0; i < ra->fn->count; i++) {
		IRInstr *in = ra->ir->instrs + ra->fn->start + i;
		int tail = in->op == IR_CALL && cg_is_tail_call(ra->ir, ra->fn, ra->regs, ra->ctx, in);

		if (in->op == IR_RET || tail)
			ra->ctx->restore_at[i] = mask;
	}
}

static void shrink_alloc (Shrink *s)
{
	s->words = (s->blocks + 63) >> 6;
	s->dom = arena_alloc(s->arena, (size_t)s->blocks * s->words * sizeof(uint64_t));
	s->ndom = arena_alloc(s->arena, (size_t)s->blocks * s->words * sizeof(uint64_t));
	s->dom_row = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint64_t *));
	s->ndom_row = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint64_t *));
	for (uint32_t b = 0; b < s->blocks; b++) {
		s->dom_row[b] = s->dom + (size_t)b * s->words;
		s->ndom_row[b] = s->ndom + (size_t)b * s->words;
	}
	s->touch = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint64_t));
	s->saved = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint64_t));
	s->stack = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint32_t));
	s->stamp = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint32_t));
	s->iters = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint32_t));
	s->order = arena_alloc(s->arena, (size_t)s->blocks * sizeof(uint32_t));
	s->reach = arena_alloc(s->arena, s->blocks);
	s->is_exit = arena_alloc(s->arena, s->blocks);
	s->cyclic = arena_alloc(s->arena, s->blocks);
	s->exit_ok = arena_alloc(s->arena, s->blocks);
	memset(s->touch, 0, (size_t)s->blocks * sizeof(uint64_t));
	memset(s->saved, 0, (size_t)s->blocks * sizeof(uint64_t));
	memset(s->stamp, 0, (size_t)s->blocks * sizeof(uint32_t));
	memset(s->is_exit, 0, s->blocks);
	memset(s->cyclic, 0, s->blocks);
	memset(s->exit_ok, 0, s->blocks);
}

void shrink_wrap (RegAlloc *ra)
{
	Shrink s = { .ra = ra, .arena = ra->arena, .blocks = ra->cfg.block_count };

	if (!ra->ctx->callee_used || !ra->words) return;
	if (s.blocks == 0 || s.blocks > SHRINK_MAX_BLOCKS || has_self_tail(ra)) {
		save_all(ra);
		return;
	}
	shrink_alloc(&s);
	build_adj(&s);
	mark_reach(&s);
	mark_exits(&s);
	mark_cyclic(&s);
	dom_init(&s);
	while (dom_step(&s))
		;
	mark_exits_ok(&s);
	touch_instrs(&s);
	touch_edges(&s);
	for (uint32_t r = 0; r < 64; r++)
		if (ra->ctx->arch->callee_mask >> r & 1)
			plan_reg(&s, r);
	mark_restore(&s);
}
