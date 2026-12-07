#include "codegen/x86-64/common.h"
#include <stdio.h>
#include <stdlib.h>

void x86_clobber (X86Fn *f, uint8_t r)
{
	if (r < 64) f->clobbers |= 1ull << r;
}

uint64_t x86_call_clobbers (void *user, IRInstr *call)
{
	X86Fn *f = user;
	const ArchDesc *arch = f->ctx.arch;
	uint64_t mask = call->op == IR_CALL_IND || !f->fn_clobber
			? (X86_CALLER_MASK | X86_XMM_MASK) : f->fn_clobber[call->target];
	uint32_t n = call->argc < arch->arg_reg_max ? call->argc : arch->arg_reg_max;
	uint32_t sse = x86_call_sse_count(f, call);

	for (uint32_t k = 0; k < n; k++)
		mask |= 1ull << arch->arg_regs[k];
	for (uint32_t k = 0; k < sse; k++)
		mask |= 1ull << (X86_XMM_BASE + k);
	return mask;
}

static void move_one (X86Fn *f, uint32_t k, uint32_t off, int restore)
{
	int at = x86_slot_off(f, off);

	if (k >= X86_XMM_BASE && restore) {
		x86_clobber(f, (uint8_t)k);
		cg_printf(f->cg, "\tmovq %d(%s), %%xmm%u\n", at, f->base, k - X86_XMM_BASE);
		return;
	}
	if (k >= X86_XMM_BASE) {
		cg_printf(f->cg, "\tmovq %%xmm%u, %d(%s)\n", k - X86_XMM_BASE, at, f->base);
		return;
	}
	if (restore) {
		cg_printf(f->cg, "\tmovq %d(%s), %s\n", at, f->base, reg_name(k, 8));
		x86_clobber(f, (uint8_t)k);
		return;
	}
	cg_printf(f->cg, "\tmovq %s, %d(%s)\n", reg_name(k, 8), at, f->base);
	if (X86_CALLEE_MASK >> k & 1)
		cg_printf(f->cg, "\t.cfi_offset %s, %d\n", reg_name(k, 8), -(int)(off + 8));
}

void x86_move_saved (X86Fn *f, uint64_t mask, int restore)
{
	uint32_t off = f->regsave;

	for (uint32_t k = 0; k < X86_XMM_BASE + X86_XMM_NUM; k++) {
		if (!(f->savemask >> k & 1)) continue;
		off += 8;
		if (mask >> k & 1) move_one(f, k, off, restore);
	}
}

int x86_phys_reg (X86Fn *f, uint32_t vreg)
{
	int8_t h = f->regs[vreg].home[f->blk];

	if (h < 0 || h >= X86_XMM_BASE || f->regs[vreg].cstate == VR_CONST) return -1;
	return h;
}

int x86_phys_xmm (X86Fn *f, uint32_t vreg)
{
	int8_t h = f->regs[vreg].home[f->blk];

	return h >= X86_XMM_BASE ? h - X86_XMM_BASE : -1;
}

uint64_t x86_home_bit (X86Fn *f, uint32_t vreg)
{
	int p = vreg == NO_REG ? -1 : x86_phys_reg(f, vreg);

	return p < 0 ? 0 : 1ull << p;
}

void x86_begin_instr (X86Fn *f, IRInstr *i)
{
	uint32_t *src[3];
	int n = get_srcs(i, src);

	f->at = (uint32_t)(i - (f->cg->ir->instrs + f->fn->start));
	f->blk = f->ctx.ins_block[f->at];
	f->pool = f->ctx.free_regs[f->at];
	f->busy = x86_home_bit(f, i->dst);
	for (int k = 0; k < n; k++)
		f->busy |= x86_home_bit(f, *src[k]);
}

static void regalloc_violation (X86Fn *f, const char *what)
{
	fprintf(stderr, "internal error: regalloc contract broken in '%.*s', instr %u: %s\n",
			(int)f->fn->len, f->fn->name, f->at, what);
	exit(1);
}

static void regalloc_fixed_violation (X86Fn *f, uint8_t r)
{
	fprintf(stderr, "internal error: regalloc contract broken in '%.*s', instr %u: "
			"fixed register %s is not free\n",
			(int)f->fn->len, f->fn->name, f->at, reg_name(r, 8));
	exit(1);
}

uint8_t x86_grab (X86Fn *f)
{
	uint64_t m = f->pool & ~f->busy;
	if (!m) regalloc_violation(f, "no scratch register available");

	uint8_t r = (uint8_t)__builtin_ctzll(m);
	f->pool &= ~(1ull << r);
	x86_clobber(f, r);
	return r;
}

void x86_take_fixed (X86Fn *f, uint8_t r, uint32_t keeps)
{
	if (keeps != NO_REG && x86_phys_reg(f, keeps) == r) return;
	if (!(f->pool >> r & 1)) regalloc_fixed_violation(f, r);
	f->pool &= ~(1ull << r);
	x86_clobber(f, r);
}

void x86_take_fixed_rw (X86Fn *f, uint8_t r)
{
	if (!(f->pool >> r & 1)) regalloc_fixed_violation(f, r);
	f->pool &= ~(1ull << r);
	x86_clobber(f, r);
}

uint8_t x86_work_reg (X86Fn *f, uint32_t dst, uint64_t avoid)
{
	int d = x86_phys_reg(f, dst);

	if (d >= 0 && !(avoid >> d & 1)) return (uint8_t)d;
	return x86_grab(f);
}

void x86_check_arg_group (X86Fn *f, IRInstr *first, IRInstr *end)
{
	IRInstr *base = f->cg->ir->instrs + f->fn->start;
	IRInstr *a = first;
	uint32_t k = 0;

	while (a < end && a->op == IR_ARG) {
		f->blk = f->ctx.ins_block[a - base];
		if (a->target != k) {
			f->at = (uint32_t)(a - base);
			regalloc_violation(f, "ARG targets must ascend from 0 without gaps");
		}
		k++;
		a++;
	}
	if (a >= end || (a->op != IR_CALL && a->op != IR_CALL_IND) || a->argc != k) {
		f->at = (uint32_t)(first - base);
		regalloc_violation(f, "ARG group must end in CALL with argc == length");
	}
}
