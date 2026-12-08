#include "destroy/buf.h"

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
	if (b->count == b->cap) {
		uint32_t old_cap = b->cap;

		b->cap = old_cap << 1;
		b->instrs = arena_realloc_block(ir->arena, b->instrs, old_cap * sizeof(IRInstr), b->cap * sizeof(IRInstr));
		b->origins = arena_realloc_block(ir->arena, b->origins, old_cap * sizeof(uint8_t), b->cap * sizeof(uint8_t));
		b->ids = arena_realloc_block(ir->arena, b->ids, old_cap * sizeof(uint32_t), b->cap * sizeof(uint32_t));
	}
	b->instrs[b->count] = *in;
	b->origins[b->count] = origin;
	b->ids[b->count] = id;
	b->count++;
}