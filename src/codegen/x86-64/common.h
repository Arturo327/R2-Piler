#ifndef X86_64_COMMON_H
#define X86_64_COMMON_H

#include <stdint.h>

#include "codegen/x86-64/x86_64.h"
#include "codegen/regalloc/regalloc.h"
#include "codegen/parallel.h"
#include "ir/ir.h"

#define RED_ZONE 128
#define X86_REG_NUM 14
#define X86_CALLEE_MASK 0x3E00ull
#define X86_CALLER_MASK 0x1FFull
#define ARG_REGS_MASK 0x7Eull
#define X86_ARG_REG_MAX 6
#define X86_SSE_ARG_MAX 8
#define X86_SCRATCH_MAX 2
#define X86_XMM_BASE 16
#define X86_XMM_NUM 14
#define X86_XMM_MASK (0x3FFFull << X86_XMM_BASE)
#define X86_FSCR0 14
#define X86_FSCR1 15

enum {
	XA_GP = 0,
	XA_SSE,
	XA_STACK
};

enum {
	RAX = 0,
	RCX = 1,
	RDX = 2
};

typedef struct X86Fn {
	CodeGen *cg;
	IRFn *fn;

	const char *base;

	Reg *regs;
	RegCtx ctx;
	uint32_t *blocks;
	EdgeMoves *edges;
	uint64_t *saves;
	uint8_t *stub_done;
	uint8_t *dw_labeled;
	uint8_t *dw_inline;

	PMove *moves;
	PMove *fmoves;
	PMove *pm_regs;
	PMAction *acts;

	uint64_t *frees;

	uint32_t at;
	uint32_t blk;
	uint32_t regsave;
	uint64_t pool;
	uint64_t busy;

	uint64_t *fn_clobber;
	uint64_t clobbers;

	uint32_t outgoing;
	uint32_t frame;
	uint64_t savemask;
	uint8_t leaf;
	uint8_t ind_callee;
} X86Fn;

extern const char *x86_regs_names[];
extern const char x86_mem_suf[9];
extern const uint8_t x86_arg_regs[6];

static inline const char *reg_name (uint8_t reg, uint8_t size)
{
	uint8_t idx = size == 1 ? 0 : size == 2 ? 1 : size == 4 ? 2
			: size == 8 ? 3 : 0;

	return x86_regs_names[(idx << 4) + reg];
}

IRInstr *x86_next_live (X86Fn *f, IRInstr *i, IRInstr *end);
void x86_layout_fn (X86Fn *f);
int x86_slot_off (X86Fn *f, uint32_t slot);

void x86_move_saved (X86Fn *f, uint64_t mask, int restore);
void x86_begin_instr (X86Fn *f, IRInstr *i);
int x86_phys_reg (X86Fn *f, uint32_t vreg);
int x86_phys_xmm (X86Fn *f, uint32_t vreg);
void x86_fload (X86Fn *f, uint8_t x, uint32_t vreg);
void x86_fstore (X86Fn *f, uint8_t x, uint32_t vreg);
void x86_make_fmove (X86Fn *f, IRInstr *i);
void x86_xmm_parallel_move (X86Fn *f, PMove *moves, uint32_t count);
uint64_t x86_home_bit (X86Fn *f, uint32_t vreg);
uint8_t x86_grab (X86Fn *f);
void x86_take_fixed (X86Fn *f, uint8_t r, uint32_t keeps);
void x86_take_fixed_rw (X86Fn *f, uint8_t r);
void x86_clobber (X86Fn *f, uint8_t r);
uint64_t x86_call_clobbers (void *user, IRInstr *call);
uint8_t x86_work_reg (X86Fn *f, uint32_t dst, uint64_t avoid);
void x86_check_arg_group (X86Fn *f, IRInstr *first, IRInstr *end);

const char *x86_load_op (TypeId t, uint8_t *size);
const char *x86_load_op_bits (uint8_t size, uint8_t sign, uint8_t *w);
int64_t x86_const_ext (X86Fn *f, uint32_t vreg);
void x86_load_imm (X86Fn *f, uint8_t reg, int64_t v);
void x86_load_reg (X86Fn *f, uint8_t reg, uint32_t vreg);
void x86_load_reg64 (X86Fn *f, uint8_t reg, uint32_t vreg);
void x86_load_reg_keep_flags (X86Fn *f, uint8_t reg, uint32_t vreg);
void x86_store_reg (X86Fn *f, uint8_t reg, uint32_t vreg);
void x86_store_imm (X86Fn *f, uint32_t vreg, int64_t v);
void x86_op_reg (X86Fn *f, const char *op, uint8_t w, uint32_t vreg, uint8_t size);

void x86_make_globals (CodeGen *c);
void x86_make_strings (CodeGen *c);
void x86_make_jump_tables (CodeGen *c);
void x86_make_ld_global (X86Fn *f, IRInstr *i);
void x86_make_str_global (X86Fn *f, IRInstr *i);
void x86_make_addr_local (X86Fn *f, IRInstr *i);
void x86_make_addr_global (X86Fn *f, IRInstr *i);
void x86_make_ld_ptr (X86Fn *f, IRInstr *i);
void x86_make_str_ptr (X86Fn *f, IRInstr *i);
void x86_make_str_lit (X86Fn *f, IRInstr *i);
void x86_make_fn_addr (X86Fn *f, IRInstr *i);
void x86_make_ld_local (X86Fn *f, IRInstr *i);
void x86_make_str_local (X86Fn *f, IRInstr *i);

void x86_make_edge (X86Fn *f, uint32_t at, int taken);
void x86_make_stubs (X86Fn *f);

void x86_parallel_move (X86Fn *f, PMove *moves, uint32_t count);
int x86_make_param (X86Fn *f, IRInstr *i);
void x86_make_move (X86Fn *f, IRInstr *i);

uint64_t x86_shift_amt (uint64_t v);
int x86_make_arith (X86Fn *f, IRInstr *i);
int x86_try_mul_add (X86Fn *f, IRInstr *i);
void x86_make_shift (X86Fn *f, IRInstr *i);
void x86_make_unary (X86Fn *f, IRInstr *i, const char *op);
void x86_make_not_l (X86Fn *f, IRInstr *i);

void x86_make_divmod (X86Fn *f, IRInstr *i);

int x86_make_cmp_instr (X86Fn *f, IRInstr *i);
void x86_make_select (X86Fn *f, IRInstr *i);
int x86_const_jump (X86Fn *f, IRInstr *i);
void x86_make_jump (X86Fn *f, IRInstr *i);
void x86_make_jump_table (X86Fn *f, IRInstr *i);

IRInstr *x86_tail_ret (IRInstr *call);
int x86_make_tail_call (X86Fn *f, IRInstr *i);
int x86_make_arg (X86Fn *f, IRInstr *i);
int x86_make_call (X86Fn *f, IRInstr *i);
void x86_make_ret (X86Fn *f, IRInstr *i);

int x86_make_rmw (X86Fn *f, IRInstr *a);
int x86_try_rmw_inplace (X86Fn *f, IRInstr *i);

void x86_make_fn (X86Fn *f);

int x86_op_reg_tmp (X86Fn *f, uint32_t vreg, uint8_t size);
int x86_rmw_fits (X86Fn *f, IRInstr *i, int8_t src2_home);

uint32_t x86_const_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_move_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_str_global_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_ld_ptr_scratch (const int8_t *h);
uint32_t x86_str_ptr_scratch (const int8_t *h);
uint32_t x86_arith_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_unary_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_divmod_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_cmp_scratch (X86Fn *f, IRInstr *i, const int8_t *h);
uint32_t x86_select_scratch (X86Fn *f, IRInstr *i, const int8_t *h);

int x86_abi_slot (IRFn *fn, IRInstr *first, uint32_t k, uint32_t *reg, uint32_t *off);
int x86_abi_kind (X86Fn *f, IRInstr *in, uint32_t *reg, uint32_t *off);
uint32_t x86_call_stack_bytes (X86Fn *f, IRInstr *call);
uint32_t x86_call_sse_count (X86Fn *f, IRInstr *call);

void x86_make_farith (X86Fn *f, IRInstr *i);
void x86_make_fneg (X86Fn *f, IRInstr *i);
void x86_make_fcmp (X86Fn *f, IRInstr *i);
void x86_make_cvt (X86Fn *f, IRInstr *i);
uint32_t x86_fcvt_scratch (IRFn *fn, IRInstr *i, const int8_t *h);
void x86_make_fstack_arg (X86Fn *f, IRInstr *arg, uint32_t off, int tail);
void x86_make_fstack_param (X86Fn *f, IRInstr *p, uint32_t off);
uint32_t x86_arg_scratch (X86Fn *f, IRInstr *i, const int8_t *h);

#endif
