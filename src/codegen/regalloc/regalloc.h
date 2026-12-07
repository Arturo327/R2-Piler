#ifndef REGALLOC_H
#define REGALLOC_H

#include <stdint.h>

#include "ir/ir.h"
#include "ir/cfg.h"
#include "arena/arena.h"

#define VR_NO_HOME -1
#define VR_SPILL -2

enum {
	VR_NONE = 0,
	VR_CONST = 1,
	VR_MEM = 2,
	VR_ALIAS = 3,
	VR_GLOBAL = 4
};

typedef enum {
	REG_COND_ANY = 0,
	REG_COND_FIXED,
	REG_COND_CLASSES,
	REG_COND_HINT
} RegCondType;

typedef struct OpCond {
	union {
		int16_t reg;
		uint64_t mask;
	};
	uint8_t type;
} OpCond;

typedef struct OpNeeds {
	OpCond src1;
	OpCond src2;
	OpCond dst;

	uint64_t destroy_mask;
} OpNeeds;

typedef struct Reg {
	int8_t *home;
	int64_t cval;

	uint32_t uses;
	uint32_t slot;
	uint8_t defs;

	uint8_t cstate;
	uint8_t spill;
} Reg;

typedef struct EdgeMove {
	uint32_t vreg;
	int8_t from;
	int8_t to;
} EdgeMove;

typedef struct EdgeMoves {
	uint32_t first;
	uint32_t fall;
	uint32_t taken;
} EdgeMoves;

enum {
	SC_DST = 0,
	SC_SRC1,
	SC_SRC2,
	SC_COND,
	SC_COUNT
};

typedef uint32_t (*ScratchFn) (void *user, IRInstr *in, const int8_t *homes);
typedef uint64_t (*ClobberFn) (void *user, IRInstr *call);
typedef int (*AbiFn) (void *user, IRInstr *in);

typedef struct ArchDesc {
	const OpNeeds *needs;
	const uint8_t *arg_regs;
	ScratchFn scratch_need;
	ClobberFn call_clobbers;

	AbiFn abi_hint;
	AbiFn tail_fit;
	uint64_t gp_mask;
	uint64_t fp_mask;
	uint64_t fp_callee_mask;

	uint64_t callee_mask;
	uint64_t caller_mask;
	uint64_t callee_all;
	int fp_ret;
	uint32_t arg_reg_max;
	uint32_t scratch_max;
} ArchDesc;

typedef struct RegCtx {
	const ArchDesc *arch;
	void *user;

	uint32_t *ins_block;
	uint64_t *save;
	uint64_t *save_in;
	uint64_t *restore_at;
	uint64_t *free_regs;
	uint8_t *dead;

	EdgeMoves *edges;
	EdgeMove *moves;

	uint32_t block_count;
	uint32_t move_count;
	uint64_t callee_used;
} RegCtx;

typedef struct RegAlloc {
	Arena *arena;
	IR *ir;
	IRFn *fn;
	Reg *regs;
	RegCtx *ctx;

	CfgBlock *blocks;
	uint32_t *lmap;
	uint32_t *lrefs;
	uint64_t *live;
	uint64_t *tmp;

	EdgeMove *moves;
	uint32_t move_cap;
	uint32_t move_count;

	Cfg cfg;
	uint64_t all;
	uint32_t words;
	uint32_t entry;

	uint8_t spill_all;
} RegAlloc;

void regalloc (RegAlloc *ra);

#endif
