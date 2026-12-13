#include "destroy/buf.h"

#include <string.h>

static void buf_grow (IR *ir, IRBuf *b, uint32_t need)
{
	while (b->cap < need) {
		uint32_t old_cap = b->cap;

		b->cap = old_cap << 1;
		b->instrs = arena_realloc_block(ir->arena, b->instrs, old_cap * sizeof(IRInstr), b->cap * sizeof(IRInstr));
		b->origins = arena_realloc_block(ir->arena, b->origins, old_cap * sizeof(uint8_t), b->cap * sizeof(uint8_t));
		b->ids = arena_realloc_block(ir->arena, b->ids, old_cap * sizeof(uint32_t), b->cap * sizeof(uint32_t));
	}
}

void buf_init (IR *ir, IRBuf *b, uint32_t cap)
{
	b->instrs = arena_alloc_block(ir->arena, sizeof(IRInstr) * cap);
	b->origins = arena_alloc_block(ir->arena, sizeof(uint8_t) * cap);
	b->ids = arena_alloc_block(ir->arena, sizeof(uint32_t) * cap);
	b->count = 0;
	b->cap = cap;
}

void buf_push (IR *ir, IRBuf *b, const IRInstr *in, uint8_t origin, uint32_t id)
{
	if (b->count == b->cap) buf_grow(ir, b, b->count + 1);
	b->instrs[b->count] = *in;
	b->origins[b->count] = origin;
	b->ids[b->count] = id;
	b->count++;
}

void buf_push_range (IR *ir, IRBuf *b, const IRInstr *in, const uint8_t *origins, const uint32_t *ids, uint32_t n)
{
	if (!n) return;
	if (b->count + n > b->cap) buf_grow(ir, b, b->count + n);
	memcpy(b->instrs + b->count, in, sizeof(IRInstr) * n);
	memcpy(b->origins + b->count, origins, n);
	memcpy(b->ids + b->count, ids, sizeof(uint32_t) * n);
	b->count += n;
}
