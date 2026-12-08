#ifndef DESTROY_BUF_H
#define DESTROY_BUF_H

#include "ir/ir.h"

/* Instruction stream under construction, with the side tables that run
 * parallel to `IRInstr`s (origin, origin id). */
typedef struct IRBuf {
	IRInstr *instrs;
	uint8_t *origins;
	uint32_t *ids;
	uint32_t count;
	uint32_t cap;
} IRBuf;

void buf_init (IR *ir, IRBuf *b, uint32_t cap);
void buf_push (IR *ir, IRBuf *b, const IRInstr *in, uint8_t origin, uint32_t id);

#endif