#ifndef DESTROY_BUF_H
#define DESTROY_BUF_H

#include "ir/ir.h"

typedef struct IRBuf {
	IRInstr *instrs;
	uint8_t *origins;
	uint32_t *ids;
	uint32_t count;
	uint32_t cap;
} IRBuf;

typedef struct RangeSpec {
	const IRInstr *in;
	const uint8_t *origins;
	const uint32_t *ids;
	uint32_t n;
} RangeSpec;

void buf_init (IR *ir, IRBuf *b, uint32_t cap);
void buf_push (IR *ir, IRBuf *b, const IRInstr *in, uint8_t origin, uint32_t id);
void buf_push_range (IR *ir, IRBuf *b, const RangeSpec *r);

#endif
