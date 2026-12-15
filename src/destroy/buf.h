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

typedef struct CloneSpec {
	IR *ir;
	IRBuf *b;
	int mode;
	int32_t *regmap;
	uint32_t regmap_count;
	TypeId *regtypes;
	uint32_t var_reg;
	uint32_t holder;
	int cell_target;
	int holder_is_addr;
	int origin_from_src;
	uint32_t origin_id;
	int append_ir;
	int skip_param_ret;
} CloneSpec;

void clone_range (CloneSpec *sp, const IRInstr *body, const uint8_t *origins,
		const uint32_t *ids, uint32_t count);

#endif
