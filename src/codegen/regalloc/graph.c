#include "codegen/regalloc/common.h"

#include <string.h>

static void alloc_graph (Graph *g)
{
	Arena *a = g->cr->arena;
	uint32_t regs = g->cr->fn->reg_count;
	uint32_t blocks = g->cr->ctx->block_count;
	size_t adj_bytes = (size_t)g->node_cap * g->stride * sizeof(uint64_t);

	g->nodes = arena_alloc(a, (size_t)g->node_cap * sizeof(CRNode));
	g->adj = arena_alloc(a, adj_bytes);
	g->live = arena_alloc(a, (size_t)g->stride * sizeof(uint64_t));
	g->vlive = arena_alloc(a, (size_t)((regs + 63) >> 6) * sizeof(uint64_t));
	g->id = arena_alloc(a, (size_t)regs * sizeof(uint32_t));
	g->root = arena_alloc(a, (size_t)regs * sizeof(uint32_t));
	g->stack = arena_alloc(a, (size_t)g->node_cap * sizeof(uint32_t));
	g->cfg_first = arena_alloc(a, (size_t)(blocks + 1) * sizeof(uint32_t));
	g->order = arena_alloc(a, (size_t)blocks * sizeof(uint32_t));
	g->aff = arena_alloc(a, (size_t)g->cap * sizeof(Affinity));
	g->done = arena_alloc(a, (size_t)blocks);
	memset(g->done, 0, (size_t)blocks);

	memset(g->adj, 0, adj_bytes);
	memset(g->id, 0xFF, (size_t)regs * sizeof(uint32_t));
}

static void init_rows (Graph *g)
{
	uint64_t *row = g->adj;

	for (uint32_t i = 0; i < g->node_cap; i++) {
		g->nodes[i].row = row;
		row += g->stride;
	}
}

static void init_roots (Graph *g)
{
	Reg *regs = g->cr->regs;

	for (uint32_t v = 0; v < g->cr->fn->reg_count; v++)
		g->root[v] = regs[v].cstate == VR_ALIAS ? regs[v].slot : v;
}

static void init_blocks (Graph *g)
{
	Cfg *cfg = g->cr->cfg;
	RegCtx *ctx = g->cr->ctx;
	uint32_t base = g->cr->fn->start;
	uint32_t c = 0;

	g->cfg_first[0] = 0;
	for (uint32_t b = 0; b < cfg->block_count; b++) {
		uint32_t blk = ctx->ins_block[cfg->blocks[b].start - base];

		while (c < blk) {
			c++;
			g->cfg_first[c] = b;
		}
	}
	g->cfg_first[ctx->block_count] = cfg->block_count;

	for (uint32_t i = 0; i < ctx->block_count; i++)
		g->order[i] = i;
}

static uint32_t edge_weight (Graph *g, const CfgBlock *from, const CfgBlock *to)
{
	const int16_t *w = g->cr->w;
	uint32_t base = g->cr->fn->start;
	int16_t a = w[from->start - base + from->count - 1];
	int16_t b = w[to->start - base];

	return (uint32_t)(a < b ? a : b);
}

static void add_edge (Graph *g, uint32_t from, uint32_t to, uint32_t wt, int fill)
{
	if (!fill) {
		g->nb_first[from + 1]++;
		g->nb_first[to + 1]++;
		return;
	}
	uint32_t k = g->nb_cur[from]++;
	g->nb_part[k] = to;
	g->nb_wt[k] = wt;
	k = g->nb_cur[to]++;
	g->nb_part[k] = from;
	g->nb_wt[k] = wt;
}

static void visit_edges (Graph *g, int fill)
{
	Cfg *cfg = g->cr->cfg;
	RegCtx *ctx = g->cr->ctx;
	uint32_t base = g->cr->fn->start;

	for (uint32_t b = 0; b < cfg->block_count; b++) {
		CfgBlock *blk = cfg->blocks + b;
		uint32_t from = ctx->ins_block[blk->start - base];

		for (uint32_t k = 0; k < blk->succ_count; k++) {
			CfgBlock *dst = cfg->blocks + blk->succ[k];
			uint32_t to = ctx->ins_block[dst->start - base];

			if (from != to) add_edge(g, from, to, edge_weight(g, blk, dst), fill);
		}
	}
}

static void build_neighbors (Graph *g)
{
	uint32_t blocks = g->cr->ctx->block_count;
	Arena *a = g->cr->arena;

	g->nb_first = arena_alloc(a, ((size_t)blocks + 1) * sizeof(uint32_t));
	g->nb_cur = arena_alloc(a, (size_t)blocks * sizeof(uint32_t));
	memset(g->nb_first, 0, ((size_t)blocks + 1) * sizeof(uint32_t));
	visit_edges(g, 0);
	for (uint32_t p = 0; p < blocks; p++)
		g->nb_first[p + 1] += g->nb_first[p];

	g->nb_part = arena_alloc(a, (size_t)g->nb_first[blocks] * sizeof(uint32_t));
	g->nb_wt = arena_alloc(a, (size_t)g->nb_first[blocks] * sizeof(uint32_t));
	memcpy(g->nb_cur, g->nb_first, (size_t)blocks * sizeof(uint32_t));
	visit_edges(g, 1);
}

static uint32_t graph_node_cap (ColorRegs *cr)
{
	uint32_t n = 0;

	for (uint32_t v = 0; v < cr->fn->reg_count; v++) {
		uint32_t r = cr->regs[v].cstate == VR_ALIAS ? cr->regs[v].slot : v;
		Reg *reg = cr->regs + r;

		if (reg->cstate == VR_MEM && reg->uses && !reg_addressed(cr->fn, r)) n++;
	}
	return n ? (n < GRAPH_MAX_NODES ? n : GRAPH_MAX_NODES) : 1;
}

void make_graph (ColorRegs *cr, Graph *g)
{
	uint32_t regs = cr->fn->reg_count;

	memset(g, 0, sizeof(Graph));
	g->cr = cr;
	g->cap = regs < GRAPH_MAX_NODES ? regs : GRAPH_MAX_NODES;
	g->node_cap = graph_node_cap(cr);
	g->stride = (g->node_cap + 63) >> 6;
	g->pal = cr->ctx->arch->caller_mask | cr->ctx->arch->callee_mask;
	g->xpal = cr->ctx->arch->fp_mask;

	alloc_graph(g);
	init_rows(g);
	init_roots(g);
	init_blocks(g);
	build_neighbors(g);
}

static uint32_t add_node (Graph *g, uint32_t v)
{
	uint32_t r = g->root[v];
	Reg *reg = g->cr->regs + r;

	if (g->id[r] != GRAPH_NO_NODE) return g->id[r];
	if (reg->cstate != VR_MEM || !reg->uses) return GRAPH_NO_NODE;
	if (reg_addressed(g->cr->fn, r)) return GRAPH_NO_NODE;
	if (g->node_num >= g->node_cap) return GRAPH_NO_NODE;

	CRNode *n = g->nodes + g->node_num;
	n->vreg = r;
	n->fp = (uint8_t)type_is_float(g->cr->fn->reg_types[r]);
	n->avail = n->fp ? g->xpal : g->bpal;
	n->pref = 0;
	n->hint = 0;
	n->rep = g->node_num;

	n->forbid = 0;
	n->cost = 0;
	n->cross = 0;
	n->crossmask = 0;
	n->deg = 0;
	n->state = CRN_ACTIVE;
	g->id[r] = g->node_num++;

	return g->id[r];
}

static void reset_graph (Graph *g)
{
	for (uint32_t i = 0; i < g->node_num; i++)
		g->id[g->nodes[i].vreg] = GRAPH_NO_NODE;

	size_t bytes = (size_t)g->node_num * g->stride * sizeof(uint64_t);
	memset(g->adj, 0, bytes);

	g->node_num = 0;
	g->stack_num = 0;
	g->aff_num = 0;
	g->merged = 0;
}

static uint64_t fixed_mask (Reg *regs, const OpCond *c, uint32_t vreg)
{
	if (c->type != REG_COND_FIXED) return 0;
	if (vreg != NO_REG && regs[vreg].cstate == VR_CONST) return 0;
	return 1ull << c->reg;
}

uint64_t needs_mask (const ArchDesc *arch, Reg *regs, IRInstr *in)
{
	const OpNeeds *n = arch->needs + in->op;

	return n->destroy_mask
			| fixed_mask(regs, &n->src1, in->src1)
			| fixed_mask(regs, &n->src2, in->src2)
			| fixed_mask(regs, &n->dst, in->dst);
}

static void forbid_live (Graph *g, uint64_t mask)
{
	for (uint32_t w = 0; w < g->stride; w++) {
		uint64_t bits = g->live[w];

		while (bits) {
			uint32_t id = (w << 6) + (uint32_t)__builtin_ctzll(bits);

			bits &= bits - 1;
			g->nodes[id].forbid |= mask;
		}
	}
}

static uint32_t live_add (Graph *g, uint32_t v)
{
	uint32_t id = add_node(g, v);

	if (id != GRAPH_NO_NODE)
		g->live[id >> 6] |= 1ull << (id & 63);
	return id;
}

static void load_live (Graph *g, uint32_t b)
{
	uint32_t words = (g->cr->fn->reg_count + 63) >> 6;

	memset(g->live, 0, (size_t)g->stride * sizeof(uint64_t));
	cfg_live_out(g->cr->cfg, b, g->vlive, words);
	for (uint32_t w = 0; w < words; w++) {
		uint64_t bits = g->vlive[w];

		while (bits) {
			live_add(g, (w << 6) + (uint32_t)__builtin_ctzll(bits));
			bits &= bits - 1;
		}
	}
}

static void link_live (Graph *g, uint32_t a)
{
	for (uint32_t w = 0; w < g->stride; w++) {
		uint64_t bits = g->live[w];

		while (bits) {
			uint32_t b = (w << 6) + (uint32_t)__builtin_ctzll(bits);
			bits &= bits - 1;
			if (b != a && g->nodes[a].fp == g->nodes[b].fp) {
				g->nodes[a].row[b >> 6] |= 1ull << (b & 63);
				g->nodes[b].row[a >> 6] |= 1ull << (a & 63);
			}
		}
	}
}

static void clique_live (Graph *g)
{
	for (uint32_t w = 0; w < g->stride; w++) {
		uint64_t bits = g->live[w];

		while (bits) {
			uint32_t a = (w << 6) + (uint32_t)__builtin_ctzll(bits);
			bits &= bits - 1;
			link_live(g, a);
		}
	}
}

static void cross_live (Graph *g, uint32_t wt, uint64_t clob)
{
	for (uint32_t w = 0; w < g->stride; w++) {
		uint64_t bits = g->live[w];

		while (bits) {
			uint32_t id = (w << 6) + (uint32_t)__builtin_ctzll(bits);
			bits &= bits - 1;
			g->nodes[id].cross += wt;
			g->nodes[id].crossmask |= clob;
		}
	}
}

static void hint_node (Graph *g, uint32_t vreg, uint32_t reg)
{
	if (vreg == NO_REG) return;
	uint32_t id = g->id[g->root[vreg]];
	if (id == GRAPH_NO_NODE) return;
	uint64_t cls = g->nodes[id].fp ? g->cr->ctx->arch->fp_mask : g->pal;

	if (cls >> reg & 1) g->nodes[id].hint |= 1ull << reg;
}

static void hint_abi (Graph *g, IRInstr *in)
{
	const ArchDesc *arch = g->cr->ctx->arch;
	uint32_t v = in->op == IR_RET ? in->src1 : in->dst;
	int ret = in->op == IR_CALL || in->op == IR_CALL_IND || in->op == IR_RET;
	int reg = -1;

	if (ret && v != NO_REG && type_is_float(g->cr->fn->reg_types[v]))
		hint_node(g, v, (uint32_t)arch->fp_ret);
	if (in->op != IR_PARAM && in->op != IR_ARG) return;
	if (arch->abi_hint) reg = arch->abi_hint(g->cr->ctx->user, in);
	else if (in->target < arch->arg_reg_max) reg = arch->arg_regs[in->target];
	if (reg >= 0)
		hint_node(g, in->op == IR_PARAM ? in->dst : in->src1, (uint32_t)reg);
}

static void hint_instr (Graph *g, IRInstr *in)
{
	RegCtx *ctx = g->cr->ctx;
	const OpNeeds *nd = ctx->arch->needs + in->op;

	if (nd->dst.type == REG_COND_HINT || nd->dst.type == REG_COND_FIXED)
		hint_node(g, in->dst, (uint32_t)nd->dst.reg);
	if (nd->src1.type == REG_COND_HINT || nd->src1.type == REG_COND_FIXED)
		hint_node(g, in->src1, (uint32_t)nd->src1.reg);
	if (nd->src2.type == REG_COND_HINT || nd->src2.type == REG_COND_FIXED)
		hint_node(g, in->src2, (uint32_t)nd->src2.reg);
	hint_abi(g, in);
}

static void note_affinity (Graph *g, IRInstr *in, uint32_t wt)
{
	IRFn *fn = g->cr->fn;
	uint32_t a = g->id[g->root[in->dst]];
	uint32_t b = g->id[g->root[in->src1]];

	if (a == GRAPH_NO_NODE || b == GRAPH_NO_NODE || a == b) return;
	if (g->nodes[a].fp != g->nodes[b].fp) return;
	int plain = in->op == IR_MOVE ? same_rep(fn, in->dst, in->src1)
			: types[fn->reg_types[in->dst]].size == 8;
	if (!plain || g->aff_num >= g->cap) return;
	g->aff[g->aff_num].a = a;
	g->aff[g->aff_num].b = b;
	g->aff[g->aff_num].wt = wt;
	g->aff_num++;
}

static void sweep_instr (Graph *g, IRInstr *in, uint32_t at)
{
	uint32_t wt = (uint32_t)g->cr->w[at];
	uint32_t *src[3];
	int n = get_srcs(in, src);
	uint32_t d = GRAPH_NO_NODE;

	if (in->dst != NO_REG) d = add_node(g, in->dst);
	if (d != GRAPH_NO_NODE) {
		link_live(g, d);
		g->nodes[d].cost += wt;
		g->live[d >> 6] &= ~(1ull << (d & 63));
	}

	if (in->op == IR_CALL || in->op == IR_CALL_IND) {
		const ArchDesc *arch = g->cr->ctx->arch;
		uint64_t clob = arch->call_clobbers
				? arch->call_clobbers(g->cr->ctx->user, in) : arch->caller_mask;

		if (clob) cross_live(g, wt, clob);
	}
	uint64_t mask = needs_mask(g->cr->ctx->arch, g->cr->regs, in);
	if (mask) forbid_live(g, mask);

	for (int k = 0; k < n; k++) {
		uint32_t s = live_add(g, *src[k]);
		if (s == GRAPH_NO_NODE) continue;
		g->nodes[s].cost += wt;
	}

	hint_instr(g, in);
	if (in->op == IR_MOVE || in->op == IR_EXTEND) note_affinity(g, in, wt);
}

static void sweep_block (Graph *g, uint32_t b)
{
	CfgBlock *blk = g->cr->cfg->blocks + b;
	IRInstr *code = g->cr->ir->instrs + blk->start;
	uint32_t base = blk->start - g->cr->fn->start;

	load_live(g, b);
	g->blk_calls = 0;
	for (uint32_t i = blk->count; i-- > 0;) {
		IRInstr *in = code + i;

		if (in->op == IR_CALL || in->op == IR_CALL_IND)
			g->blk_calls += (uint32_t)g->cr->w[base + i];
		if (in->op != IR_NOP) sweep_instr(g, in, base + i);
	}
	clique_live(g);
}

static uint64_t neighbor_pref (Graph *g, uint32_t vreg)
{
	const int8_t *home = g->cr->regs[vreg].home;
	uint32_t votes[64] = { 0 };
	uint32_t best = 0;
	uint64_t pref = 0;

	for (uint32_t k = g->nb_first[g->blk]; k < g->nb_first[g->blk + 1]; k++) {
		int h = home[g->nb_part[k]];

		if (!g->done[g->nb_part[k]] || h < 0) continue;
		votes[h] += g->nb_wt[k];
		if (votes[h] > best) best = votes[h];
	}
	for (uint32_t h = 0; best && h < 64; h++)
		if (votes[h] == best) pref |= 1ull << h;
	return pref;
}

void build_graph (Graph *g)
{
	reset_graph(g);
	g->fpal = g->pal;
	g->bpal = g->fpal;
	g->k = (uint32_t)__builtin_popcountll(g->bpal);
	if (!g->k) return;

	for (uint32_t b = g->cfg_first[g->blk]; b < g->cfg_first[g->blk + 1]; b++)
		sweep_block(g, b);

	for (uint32_t i = 0; i < g->node_num; i++)
		g->nodes[i].pref = neighbor_pref(g, g->nodes[i].vreg);
	coalesce_graph(g);
}

static uint64_t scratch_regs (Graph *g, uint32_t n)
{
	uint64_t cand = g->fpal & g->cr->ctx->arch->caller_mask;
	uint64_t m = 0;

	for (uint32_t i = 0; i < n && cand; i++) {
		uint64_t top = 1ull << (63 - __builtin_clzll(cand));

		m |= top;
		cand &= ~top;
	}
	return m;
}

void set_palette (Graph *g, uint32_t scratch)
{
	g->bpal = g->fpal & ~scratch_regs(g, scratch);
	g->k = (uint32_t)__builtin_popcountll(g->bpal);
}

void reset_nodes (Graph *g)
{
	Reg *regs = g->cr->regs;

	for (uint32_t i = 0; i < g->node_num; i++) {
		CRNode *n = g->nodes + i;

		n->deg = 0;
		for (uint32_t w = 0; w < g->stride; w++)
			n->deg += (uint32_t)__builtin_popcountll(n->row[w]);
		n->avail = (n->fp ? g->xpal : g->bpal) & ~n->forbid;
		n->state = n->rep == i ? CRN_ACTIVE : CRN_MERGED;
		regs[n->vreg].home[g->blk] = VR_SPILL;
	}
}

static uint32_t instr_scratch (Graph *g, IRInstr *in)
{
	ColorRegs *cr = g->cr;
	uint32_t v[SC_COUNT] = { in->dst, in->src1, in->src2, NO_REG };
	int8_t homes[SC_COUNT];

	if (cg_is_silent(cr->regs,
			cr->ctx->dead + (uint32_t)(in - (cr->ir->instrs + cr->fn->start)), in))
		return 0;
	if (in->op == IR_SELECT) v[SC_COND] = in->cond;
	for (uint32_t k = 0; k < SC_COUNT; k++) {
		if (v[k] == NO_REG) homes[k] = VR_NO_HOME;
		else homes[k] = cr->regs[g->root[v[k]]].home[g->blk];
	}
	return cr->ctx->arch->scratch_need(cr->ctx->user, in, homes);
}

uint32_t block_scratch (Graph *g)
{
	ColorRegs *cr = g->cr;
	uint32_t need = 0;

	if (!cr->ctx->arch->scratch_max) return 0;
	for (uint32_t b = g->cfg_first[g->blk]; b < g->cfg_first[g->blk + 1]; b++) {
		CfgBlock *blk = cr->cfg->blocks + b;
		IRInstr *code = cr->ir->instrs + blk->start;

		for (uint32_t i = 0; i < blk->count; i++) {
			uint32_t n = instr_scratch(g, code + i);

			if (n > need) need = n;
		}
	}
	return need < cr->ctx->arch->scratch_max ? need : cr->ctx->arch->scratch_max;
}
