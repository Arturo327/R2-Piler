#include "codegen/x86-64/common.h"

IRInstr *x86_next_live (X86Fn *f, IRInstr *i, IRInstr *end)
{
	i++;
	while (i < end && cg_is_silent(f->regs,
			f->ctx.dead + (uint32_t)(i - (f->cg->ir->instrs + f->fn->start)), i))
		i++;
	return i;
}

static uint32_t scan_outg (X86Fn *f)
{
	IR *ir = f->cg->ir;
	IRFn *fn = f->fn;
	uint32_t out = 0;

	f->leaf = 1;
	for (uint32_t i = 0; i < fn->count; i++) {
		IRInstr *instr = ir->instrs + fn->start + i;

		if (instr->op != IR_CALL && instr->op != IR_CALL_IND) continue;
		if (cg_is_tail_call(f->cg->ir, f->fn, f->regs, &f->ctx, instr))
			continue;
		f->leaf = 0;

		uint32_t n = x86_call_stack_bytes(f, instr);
		if (n > out) out = n;
	}
	return out;
}

static uint32_t save_area (X86Fn *f, uint32_t c)
{
	uint64_t mask = f->ctx.callee_used;

	for (uint32_t i = 0; i < f->fn->count; i++)
		mask |= f->ctx.save[i];

	f->regsave = 0;
	f->savemask = mask;
	if (!mask) return c;
	f->regsave = (c + 7) & ~7u;
	return f->regsave + 8u * (uint32_t)__builtin_popcountll(mask);
}

static uint32_t x86_scratch_by_op (void *user, IRInstr *in, const int8_t *h)
{
	X86Fn *f = user;

	switch (in->op)
	{
	case IR_CONST: return x86_const_scratch(f, in, h);
	case IR_PARAM: {
		uint32_t reg, off;

		if (type_is_float(in->data_type)) return 0;
		if (x86_abi_kind(f, in, &reg, &off) != XA_STACK) return 0;
		return h[SC_DST] == VR_SPILL;
	}
	case IR_LD_GLOBAL: return h[SC_DST] == VR_SPILL;
	case IR_STR_GLOBAL: return x86_str_global_scratch(f, in, h);
	case IR_ADDR_LOCAL: case IR_ADDR_GLOBAL: case IR_STR_LIT:
		return h[SC_DST] == VR_SPILL;
	case IR_LD_PTR: return x86_ld_ptr_scratch(h);
	case IR_STR_PTR: return x86_str_ptr_scratch(h);
	case IR_LD_LOCAL: return h[SC_DST] == VR_SPILL;
	case IR_STR_LOCAL: return h[SC_SRC2] < 0;
	case IR_MOVE: case IR_EXTEND: return x86_move_scratch(f, in, h);
	case IR_CVT: return x86_fcvt_scratch(f->fn, in, h);
	case IR_SELECT: return x86_select_scratch(f, in, h);
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_AND_A: case IR_OR_A: case IR_XOR:
		if (type_is_float(in->data_type)) return 0;
		return x86_arith_scratch(f, in, h);
	case IR_DIV: case IR_MOD:
		if (type_is_float(in->data_type)) return 0;
		return x86_divmod_scratch(f, in, h);
	case IR_RS: case IR_LS: case IR_NEG: case IR_NOT_A: case IR_NOT_L:
		if (type_is_float(in->data_type)) return 0;
		return x86_unary_scratch(f, in, h);
	case IR_EQ: case IR_NE: case IR_GT: case IR_GE: case IR_LT: case IR_LE:
		if (type_is_float(in->data_type)) {
			uint32_t need = h[SC_DST] < 0 ? 1 : 0;

			if (in->op == IR_EQ || in->op == IR_NE
					|| in->op == IR_LT || in->op == IR_LE) need++;
			return need;
		}
		return x86_cmp_scratch(f, in, h);
	case IR_ARG: return x86_arg_scratch(f, in, h);
	case IR_JMP_TBL: return 2;
	case IR_CALL_IND: return 1;
	default: return 0;
	}
}

static uint32_t x86_scratch_need (void *user, IRInstr *in, const int8_t *homes)
{
	int8_t h[SC_COUNT];

	for (int k = 0; k < SC_COUNT; k++)
		h[k] = homes[k] >= X86_XMM_BASE ? VR_SPILL : homes[k];
	return x86_scratch_by_op(user, in, h);
}

static const OpNeeds x86_64_needs[IR_COUNT] =
{
	[IR_CALL] = {
		.dst = { .type = REG_COND_HINT, .reg = RAX }
	},
	[IR_CALL_IND] = {
		.dst = { .type = REG_COND_HINT, .reg = RAX }
	},
	[IR_DIV] = {
		.src1 = { .type = REG_COND_FIXED, .reg = RAX },
		.destroy_mask = (1ull << RAX) | (1ull << RDX)
	},
	[IR_MOD] = {
		.src1 = { .type = REG_COND_FIXED, .reg = RAX },
		.destroy_mask = (1ull << RAX) | (1ull << RDX)
	},
	[IR_LS] = {
		.src2 = { .type = REG_COND_FIXED, .reg = RCX }
	},
	[IR_RS] = {
		.src2 = { .type = REG_COND_FIXED, .reg = RCX }
	},
	[IR_RET] = {
		.src1 = { .type = REG_COND_FIXED, .reg = RAX },
		.src2 = { .type = REG_COND_FIXED, .reg = RDX },
		.destroy_mask = 1ull << RAX
	},
	[IR_RETHI] = {
		.dst = { .type = REG_COND_HINT, .reg = RDX }
	}
};

static int x86_abi_hint (void *user, IRInstr *in)
{
	uint32_t reg = 0, off = 0;
	int kind = x86_abi_kind(user, in, &reg, &off);

	if (kind == XA_GP) return x86_arg_regs[reg];
	if (kind == XA_SSE) return X86_XMM_BASE + (int)reg;
	return -1;
}

static int x86_tail_fit (void *user, IRInstr *call)
{
	X86Fn *f = user;
	IRInstr *first = f->cg->ir->instrs + f->fn->start;
	uint32_t incoming = 0;

	for (uint32_t k = 0; k < f->fn->count && first[k].op == IR_PARAM; k++) {
		uint32_t reg = 0, off = 0;

		if (x86_abi_slot(f->fn, first, k, &reg, &off) != XA_STACK) continue;
		if (off + 8 > incoming) incoming = off + 8;
	}
	return x86_call_stack_bytes(f, call) <= incoming;
}

static const ArchDesc x86_arch = {
	.needs = x86_64_needs,
	.arg_regs = x86_arg_regs,
	.scratch_need = x86_scratch_need,
	.call_clobbers = x86_call_clobbers,
	.abi_hint = x86_abi_hint,
	.tail_fit = x86_tail_fit,
	.gp_mask = (1ull << X86_REG_NUM) - 1,
	.fp_mask = X86_XMM_MASK,
	.fp_callee_mask = 0,
	.callee_mask = X86_CALLEE_MASK,
	.caller_mask = X86_CALLER_MASK,
	.callee_all = X86_CALLEE_MASK,
	.fp_ret = X86_XMM_BASE,
	.arg_reg_max = X86_ARG_REG_MAX,
	.scratch_max = X86_SCRATCH_MAX
};

static void fill_regalloc (X86Fn *f)
{
	int spill_all = f->cg->opt_level == NO_OPT;

	f->ctx.arch = &x86_arch;
	f->ctx.user = f;
	f->ctx.ins_block = f->blocks;
	f->ctx.save = f->saves;
	f->ctx.free_regs = f->frees;
	f->ctx.edges = f->edges;

	RegAlloc ra = { .arena = f->cg->arena, .ir = f->cg->ir, .fn = f->fn,
		.regs = f->regs, .ctx = &f->ctx, .spill_all = (uint8_t)spill_all };

	regalloc(&ra);
}

static uint32_t max_slot (X86Fn *f)
{
	uint32_t m = 0;

	for (uint32_t r = 0; r < f->fn->reg_count; r++)
		if (f->regs[r].slot != 0 && f->regs[r].slot > m)
			m = f->regs[r].slot;
	return m;
}

void x86_layout_fn (X86Fn *f)
{
	fill_regalloc(f);

	uint32_t c = save_area(f, max_slot(f));
	f->outgoing = scan_outg(f);
	c += f->outgoing;

	f->leaf = f->leaf && c <= RED_ZONE;
	f->frame = f->leaf ? 0 : ((c + 7) & ~15u) + 8;
	f->base = "%rsp";
}

int x86_slot_off (X86Fn *f, uint32_t slot)
{
	if (!f->frame) return -(int)slot;
	return (int)(f->frame - slot);
}
