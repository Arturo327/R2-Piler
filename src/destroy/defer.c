#include "destroy/destroy.h"
#include "destroy/buf.h"
#include "ir/internal.h"

#include <string.h>

static void clone_instr (IR *ir, IRBuf *b, const IRInstr *in, const uint32_t *map, uint32_t map_count, uint32_t id)
{
	IRInstr c = *in;

	if (c.op == IR_LABEL) c.target = map[c.target];
	else if ((c.op == IR_JMP || c.op == IR_JZ || c.op == IR_JNZ)
			&& c.target < map_count && map[c.target] != NO_LABEL)
		c.target = map[c.target];
	buf_push(ir, b, &c, IR_ORIGIN_DEFER_CLONE, id);
}

static void clone_defer (IR *ir, IRBuf *b, uint32_t id)
{
	IRDefer *d = ir->defers + id;
	uint32_t map_count = ir->label_count;
	uint32_t *map = arena_alloc(ir->arena, sizeof(uint32_t) * map_count);

	for (uint32_t i = 0; i < map_count; i++) map[i] = NO_LABEL;
	for (uint32_t k = 0; k < d->body_count; k++) {
		IRInstr *in = ir->instrs + d->body_start + k;

		if (in->op == IR_LABEL) map[in->target] = ir->label_count++;
	}
	for (uint32_t k = 0; k < d->body_count; k++) {
		IRInstr *in = ir->instrs + d->body_start + k;

		clone_instr(ir, b, in, map, map_count, id);
	}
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
	buf_init(ir, &b, ir->instr_count + 64);
	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;
		uint32_t start = fn->start;

		fn->start = b.count;
		for (uint32_t k = 0; k < fn->count; k++) {
			uint32_t at = start + k;
			uint32_t run = 1;

			if (pos[at] >= 0) newpos[pos[at]] = (int32_t)b.count;
			if (ir->origins[at] == IR_ORIGIN_DEFER_ANCHOR) {
				if (!tracked || !ir->defers[ir->origin_ids[at]].smart)
					clone_defer(ir, &b, ir->origin_ids[at]);
				continue;
			}
			while (k + run < fn->count && pos[start + k + run] < 0
					&& ir->origins[start + k + run] != IR_ORIGIN_DEFER_ANCHOR)
				run++;
			buf_push_range(ir, &b, ir->instrs + at, ir->origins + at,
					ir->origin_ids + at, run);
			k += run - 1;
		}
		fn->count = b.count - fn->start;
	}
	ir->instrs = b.instrs;
	ir->origins = b.origins;
	ir->origin_ids = b.ids;
	ir->instr_count = b.count;
	ir->instr_cap = b.cap;
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (newpos[i] >= 0) ir->defers[i].body_start = (uint32_t)newpos[i];
	ir->defer_expanded = 1;
}
