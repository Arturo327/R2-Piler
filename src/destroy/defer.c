#include "destroy/destroy.h"
#include "ir/internal.h"

#include <string.h>

typedef struct InstrBuf {
	IRInstr *instrs;
	uint8_t *origins;
	uint32_t *ids;
	uint32_t count;
	uint32_t cap;
} InstrBuf;

static InstrBuf buf_init (IR *ir, uint32_t cap)
{
	InstrBuf b;

	b.instrs = arena_alloc_block(ir->arena, sizeof(IRInstr) * cap);
	b.origins = arena_alloc_block(ir->arena, sizeof(uint8_t) * cap);
	b.ids = arena_alloc_block(ir->arena, sizeof(uint32_t) * cap);
	b.count = 0;
	b.cap = cap;
	return b;
}

static void buf_grow (IR *ir, InstrBuf *b)
{
	uint32_t old_cap = b->cap;

	b->cap = old_cap << 1;
	b->instrs = arena_realloc_block(ir->arena, b->instrs,
			old_cap * sizeof(IRInstr), b->cap * sizeof(IRInstr));
	b->origins = arena_realloc_block(ir->arena, b->origins,
			old_cap * sizeof(uint8_t), b->cap * sizeof(uint8_t));
	b->ids = arena_realloc_block(ir->arena, b->ids,
			old_cap * sizeof(uint32_t), b->cap * sizeof(uint32_t));
}

static void buf_append (IR *ir, InstrBuf *b, const IRInstr *in, uint8_t origin, uint32_t id)
{
	if (b->count == b->cap) buf_grow(ir, b);
	b->instrs[b->count] = *in;
	b->origins[b->count] = origin;
	b->ids[b->count] = id;
	b->count++;
}

static void clone_instr (IR *ir, InstrBuf *b, const IRInstr *in, const uint32_t *map, uint32_t map_count)
{
	IRInstr c = *in;

	if (c.op == IR_LABEL) c.target = map[c.target];
	else if ((c.op == IR_JMP || c.op == IR_JZ || c.op == IR_JNZ)
			&& c.target < map_count && map[c.target] != NO_LABEL)
		c.target = map[c.target];
	buf_append(ir, b, &c, IR_ORIGIN_NONE, NO_REG);
}

static void clone_defer (IR *ir, InstrBuf *b, uint32_t id)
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

		clone_instr(ir, b, in, map, map_count);
	}
}

void expand_defer_anchors (IR *ir)
{
	if (ir->defer_expanded || !ir->defer_count) return;

	InstrBuf b = buf_init(ir, ir->instr_count + 64);

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;
		uint32_t start = fn->start;

		fn->start = b.count;
		for (uint32_t k = 0; k < fn->count; k++) {
			uint32_t at = start + k;

			if (ir->origins[at] == IR_ORIGIN_DEFER_ANCHOR)
				clone_defer(ir, &b, ir->origin_ids[at]);
			else
				buf_append(ir, &b, ir->instrs + at,
						ir->origins[at], ir->origin_ids[at]);
		}
		fn->count = b.count - fn->start;
	}
	ir->instrs = b.instrs;
	ir->origins = b.origins;
	ir->origin_ids = b.ids;
	ir->instr_count = b.count;
	ir->instr_cap = b.cap;
	ir->defer_expanded = 1;
}
