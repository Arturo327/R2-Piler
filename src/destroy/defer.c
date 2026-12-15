#include "destroy/destroy.h"
#include "destroy/buf.h"
#include "ir/cfg.h"
#include "ir/internal.h"

#include <string.h>

uint32_t clone_jump_table (IR *ir, const IRInstr *in, const uint32_t *map, uint32_t map_count)
{
	uint32_t count = ir->jtables[in->target].count;
	uint32_t *labels = ir->jtables[in->target].labels;
	uint32_t id = ir->jtable_count++;
	uint32_t lab;

	if (id >= ir->jtable_cap) {
		uint32_t old = ir->jtable_cap;

		ir->jtable_cap <<= 1;
		ir->jtables = arena_realloc(ir->arena, ir->jtables,
				old * sizeof(IRJumpTable), ir->jtable_cap * sizeof(IRJumpTable));
	}
	ir->jtables[id].count = count;
	ir->jtables[id].labels = arena_alloc(ir->arena,
			sizeof(uint32_t) * (count ? count : 1));
	for (uint32_t k = 0; k < count; k++) {
		lab = labels[k];
		if (lab < map_count && map[lab] != NO_LABEL) lab = map[lab];
		ir->jtables[id].labels[k] = lab;
	}
	return id;
}

static uint32_t clone_map_reg (CloneSpec *sp, uint32_t r)
{
	if (r == NO_REG || r >= sp->regmap_count) return r;
	if (sp->regmap[r] < 0)
		sp->regmap[r] = (int32_t)new_reg(sp->ir, sp->regtypes[r]);
	return (uint32_t)sp->regmap[r];
}

static void clone_remap_regs (CloneSpec *sp, IRInstr *c)
{
	if (sp->mode == 1) {
		c->dst = clone_map_reg(sp, c->dst);
		c->src1 = clone_map_reg(sp, c->src1);
		c->src2 = clone_map_reg(sp, c->src2);
		if (c->op == IR_SELECT) c->cond = clone_map_reg(sp, c->cond);
	} else if (sp->mode == 2) {
		if (sp->holder_is_addr && c->op == IR_ADDR_LOCAL
				&& c->src1 == sp->var_reg) {
			c->op = IR_MOVE;
			c->src1 = sp->holder;
			c->src2 = NO_REG;
		} else if (!sp->cell_target && c->dst == sp->var_reg)
			c->dst = sp->holder;
		else if (!sp->cell_target && c->src1 == sp->var_reg)
			c->src1 = sp->holder;
		else if (!sp->cell_target && c->src2 == sp->var_reg)
			c->src2 = sp->holder;
		else if (!sp->cell_target && c->op == IR_SELECT
				&& c->cond == sp->var_reg)
			c->cond = sp->holder;
	}
}

void clone_range (CloneSpec *sp, const IRInstr *body, const uint8_t *origins,
		const uint32_t *ids, uint32_t count)
{
	IR *ir = sp->ir;
	uint32_t map_count = ir->label_count;
	uint32_t *map = arena_alloc(ir->arena,
			sizeof(uint32_t) * (map_count ? map_count : 1));

	for (uint32_t i = 0; i < map_count; i++) map[i] = NO_LABEL;
	for (uint32_t k = 0; k < count; k++)
		if (body[k].op == IR_LABEL && body[k].target < map_count
				&& map[body[k].target] == NO_LABEL)
			map[body[k].target] = ir->label_count++;
	for (uint32_t k = 0; k < count; k++) {
		IRInstr c = body[k];
		uint8_t org = sp->origin_from_src ? origins[k] : IR_ORIGIN_DEFER_CLONE;
		uint32_t oid = sp->origin_from_src ? ids[k] : sp->origin_id;

		if (sp->skip_param_ret
				&& (c.op == IR_PARAM || c.op == IR_RET)) continue;
		if (c.op == IR_LABEL && c.target < map_count
				&& map[c.target] != NO_LABEL)
			c.target = map[c.target];
		else if ((c.op == IR_JMP || c.op == IR_JZ || c.op == IR_JNZ)
				&& c.target < map_count && map[c.target] != NO_LABEL)
			c.target = map[c.target];
		else if (c.op == IR_JMP_TBL)
			c.target = clone_jump_table(ir, body + k, map, map_count);
		clone_remap_regs(sp, &c);
		if (sp->append_ir) push_instr_origin(ir, &c, org, oid);
		else buf_push(ir, sp->b, &c, org, oid);
	}
}

static void clone_defer (IR *ir, IRBuf *b, uint32_t id)
{
	IRDefer *d = ir->defers + id;
	CloneSpec sp = { .ir = ir, .b = b, .mode = 0, .origin_id = id };

	clone_range(&sp, ir->instrs + d->body_start, NULL, NULL, d->body_count);
}

typedef struct AnchorCtx {
	IR *ir;
	IRBuf *b;
	int32_t *pos;
	int32_t *newpos;
	int tracked;
} AnchorCtx;

static void expand_anchor_fn (AnchorCtx *cx, uint32_t f)
{
	IR *ir = cx->ir;
	IRFn *fn = ir->fns + f;
	uint32_t start = fn->start;

	fn->start = cx->b->count;
	for (uint32_t k = 0; k < fn->count; k++) {
		uint32_t at = start + k;
		uint32_t run = 1;

		if (cx->pos[at] >= 0) cx->newpos[cx->pos[at]] = (int32_t)cx->b->count;
		if (ir->origins[at] == IR_ORIGIN_DEFER_ANCHOR) {
			if (!cx->tracked || !ir->defers[ir->origin_ids[at]].smart)
				clone_defer(ir, cx->b, ir->origin_ids[at]);
			continue;
		}
		while (k + run < fn->count && cx->pos[start + k + run] < 0
				&& ir->origins[start + k + run] != IR_ORIGIN_DEFER_ANCHOR)
			run++;
		RangeSpec rs = { .in = ir->instrs + at, .origins = ir->origins + at,
				.ids = ir->origin_ids + at, .n = run };

		buf_push_range(ir, cx->b, &rs);
		k += run - 1;
	}
	fn->count = cx->b->count - fn->start;
}

void expand_defer_anchors (IR *ir, int tracked)
{
	if (ir->defer_expanded || !ir->defer_count) return;

	int32_t *pos = arena_alloc(ir->arena, sizeof(int32_t) * (ir->instr_count ? ir->instr_count : 1));
	int32_t *newpos = arena_alloc(ir->arena, sizeof(int32_t) * ir->defer_count);

	memset(pos, 0xFF, sizeof(int32_t) * (ir->instr_count ? ir->instr_count : 1));
	memset(newpos, 0xFF, sizeof(int32_t) * ir->defer_count);
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].body_start < ir->instr_count)
			pos[ir->defers[i].body_start] = (int32_t)i;
	IRBuf b;
	AnchorCtx cx = { .ir = ir, .b = &b, .pos = pos, .newpos = newpos,
			.tracked = tracked };

	buf_init(ir, &b, ir->instr_count + 64);
	for (uint32_t f = 0; f < ir->fn_count; f++) expand_anchor_fn(&cx, f);
	ir->instrs = b.instrs;
	ir->origins = b.origins;
	ir->origin_ids = b.ids;
	ir->instr_count = b.count;
	ir->instr_cap = b.cap;
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (newpos[i] >= 0) ir->defers[i].body_start = (uint32_t)newpos[i];
	ir->defer_expanded = 1;
}

static uint32_t tramp_scan (IR *ir, IRFn *fn, int32_t *newlab)
{
	Cfg cfg;
	uint32_t marked = 0;

	cfg_label_span(ir, fn, &cfg.lbase, &cfg.lcount);
	uint32_t labels = cfg.lcount ? cfg.lcount : 1;

	cfg.blocks = arena_alloc(ir->arena, sizeof(CfgBlock) * fn->count);
	cfg.lmap = arena_alloc(ir->arena, sizeof(uint32_t) * labels);
	cfg.lrefs = arena_alloc(ir->arena, sizeof(uint32_t) * labels);
	cfg.work = arena_alloc(ir->arena, sizeof(uint32_t) * fn->count);
	memset(cfg.lmap, 0xFF, sizeof(uint32_t) * labels);
	cfg_fill_blocks(ir->arena, ir, fn, cfg.blocks, &cfg.block_count);
	cfg_build_lmap(ir, &cfg);
	cfg_build_edges(ir, &cfg);
	cfg_mark_reachable(&cfg);
	uint32_t *preds = arena_alloc(ir->arena, sizeof(uint32_t) * cfg.block_count);

	memset(preds, 0, sizeof(uint32_t) * cfg.block_count);
	for (uint32_t b = 0; b < cfg.block_count; b++) {
		if (!cfg.blocks[b].reachable) continue;
		for (uint32_t s = 0; s < cfg.blocks[b].succ_count; s++)
			preds[cfg.blocks[b].succ[s]]++;
	}
	for (uint32_t b = 0; b < cfg.block_count; b++) {
		CfgBlock *blk = cfg.blocks + b;

		if (!blk->reachable || !blk->count) continue;
		IRInstr *last = ir->instrs + blk->start + blk->count - 1;

		if (last->op != IR_JZ && last->op != IR_JNZ) continue;
		uint32_t tb = cfg_label_block(ir, &cfg, last->target);

		if (tb == CFG_NO_BLOCK || tb == b + 1 || preds[tb] < 2) continue;
		newlab[blk->start - fn->start + blk->count - 1] = (int32_t)ir->label_count++;
		marked++;
	}
	return marked;
}

static void tramp_push (IR *ir, IRBuf *b, uint32_t label, uint32_t target)
{
	IRInstr lab = { .dst = NO_REG, .src1 = NO_REG, .src2 = NO_REG };

	lab.op = IR_LABEL;
	lab.target = label;
	buf_push(ir, b, &lab, IR_ORIGIN_NONE, NO_REG);
	IRInstr jmp = lab;

	jmp.op = IR_JMP;
	jmp.target = target;
	buf_push(ir, b, &jmp, IR_ORIGIN_NONE, NO_REG);
}

static void tramp_remap_defers (IR *ir, const uint32_t *starts,
		const uint32_t *counts, const int32_t *deltas)
{
	for (uint32_t i = 0; i < ir->defer_count; i++)
		for (uint32_t f = 0; f < ir->fn_count; f++)
			if (ir->defers[i].body_start >= starts[f]
					&& ir->defers[i].body_start < starts[f] + counts[f]) {
				ir->defers[i].body_start += (uint32_t)deltas[f];
				break;
			}
}

typedef struct TrampCtx {
	IR *ir;
	IRBuf *b;
	uint32_t *starts;
	uint32_t *counts;
	int32_t *deltas;
} TrampCtx;

static void expand_tramp_fn (TrampCtx *cx, uint32_t f)
{
	IR *ir = cx->ir;
	IRFn *fn = ir->fns + f;
	uint32_t start = fn->start;
	uint32_t count = fn->count;

	cx->starts[f] = start;
	cx->counts[f] = count;
	int32_t *newlab = arena_alloc(ir->arena, sizeof(int32_t) * (count ? count : 1));

	memset(newlab, 0xFF, sizeof(int32_t) * (count ? count : 1));
	if (count) tramp_scan(ir, fn, newlab);
	fn->start = cx->b->count;
	for (uint32_t k = 0; k < count; k++) {
		IRInstr c = ir->instrs[start + k];

		if (newlab[k] >= 0) c.target = (uint32_t)newlab[k];
		buf_push(ir, cx->b, &c, ir->origins[start + k],
				ir->origin_ids[start + k]);
	}
	for (uint32_t k = 0; k < count; k++)
		if (newlab[k] >= 0)
			tramp_push(ir, cx->b, (uint32_t)newlab[k], ir->instrs[start + k].target);
	fn->count = cx->b->count - fn->start;
	cx->deltas[f] = (int32_t)(fn->start - start);
}

void expand_edge_trampolines (IR *ir)
{
	if (!ir->instr_count || !ir->fn_count) return;

	uint32_t *starts = arena_alloc(ir->arena, sizeof(uint32_t) * ir->fn_count);
	uint32_t *counts = arena_alloc(ir->arena, sizeof(uint32_t) * ir->fn_count);
	int32_t *deltas = arena_alloc(ir->arena, sizeof(int32_t) * ir->fn_count);
	IRBuf b;
	TrampCtx cx = { .ir = ir, .b = &b, .starts = starts, .counts = counts,
			.deltas = deltas };

	buf_init(ir, &b, ir->instr_count + 64);
	for (uint32_t f = 0; f < ir->fn_count; f++) expand_tramp_fn(&cx, f);
	ir->instrs = b.instrs;
	ir->origins = b.origins;
	ir->origin_ids = b.ids;
	ir->instr_count = b.count;
	ir->instr_cap = b.cap;
	tramp_remap_defers(ir, starts, counts, deltas);
}
