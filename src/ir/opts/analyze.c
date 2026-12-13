#include "ir/opts/common.h"

#include <string.h>

static void count_regs (IR *ir, OptFn *f)
{
	IRFn *fn = f->fn;

	memset(f->defs, 0, (size_t)fn->reg_count * sizeof(uint32_t));
	memset(f->uses, 0, (size_t)fn->reg_count * sizeof(uint32_t));

	for (uint32_t j = 0; j < fn->count; j++) {
		IRInstr *in = ir->instrs + fn->start + j;

		if (in->op == IR_NOP) continue;
		if (in->dst != NO_REG) {
			f->defs[in->dst]++;
			f->def_at[in->dst] = fn->start + j;
		}

		uint32_t *src[3];
		int n = get_srcs(in, src);
		for (int k = 0; k < n; k++)
			f->uses[*src[k]]++;
	}
}

static void count_label_refs (IR *ir, OptFn *f)
{
	uint32_t lo;
	uint32_t span;

	cfg_label_span(ir, f->fn, &lo, &span);
	memset(f->lrefs + lo, 0, (size_t)span * sizeof(uint32_t));
	for (uint32_t j = 0; j < f->fn->count; j++) {
		IRInstr *in = ir->instrs + f->fn->start + j;

		if (in->op == IR_JMP || in->op == IR_JZ || in->op == IR_JNZ)
			f->lrefs[in->target]++;
		else if (in->op == IR_JMP_TBL) {
			IRJumpTable *jt = ir->jtables + in->target;
			for (uint32_t k = 0; k < jt->count; k++) f->lrefs[jt->labels[k]]++;
		}
	}
}

void analyze_fn (Optimizer *opt, OptFn *f)
{
	cfg_fill_blocks(opt->arena, opt->ir, f->fn, f->blocks, &f->block_count);
	f->entry_end = cfg_entry_len(opt->ir, f->fn);
	opt_cfg(f, &opt->cfg);
	opt->cfg.lbase = 0;
	opt->cfg.lcount = opt->ir->label_count + 1;
	cfg_build_lmap(opt->ir, &opt->cfg);
	count_regs(opt->ir, f);
	count_label_refs(opt->ir, f);
}

static int const_bits (int64_t v, TypeId type)
{
	const Type *t = types + type;
	unsigned max = (unsigned)t->size * 8u;

	for (unsigned n = 1; n < max; n++) {
		uint64_t lim = 1ull << (n - 1);

		if (t->sign) {
			if (v >= -(int64_t)lim && v < (int64_t)lim) return (int)n;
		} else if ((uint64_t)v < (1ull << n)) return (int)n;
	}
	return (int)max;
}

static uint8_t sum_bits (uint8_t a, uint8_t b, int mul)
{
	if (!a || !b) return 0;
	unsigned n = mul ? a + b : (a > b ? a : b) + 1;
	return (uint8_t)(n > 64 ? 64 : n);
}

static inline uint8_t min_bits (uint8_t a, uint8_t b)
{
	return !a || !b ? 0 : (a < b ? a : b);
}

static uint8_t instr_bits (Optimizer *opt, OptFn *f, IRInstr *in, uint8_t *bits)
{
	if (in->data_type != TYPE_VOID && type_is_float(in->data_type)) return 0;
	switch (in->op)
	{
	case IR_CONST:
		return (uint8_t)const_bits(in->imm64, f->fn->reg_types[in->dst]);
	case IR_MOVE: case IR_RS:
		return bits[in->src1];
	case IR_NEG:
		return sum_bits(bits[in->src1], 1, 0);
	case IR_EXTEND:
		uint8_t a = (uint8_t)(types[f->fn->reg_types[in->dst]].size * 8);
		return min_bits(bits[in->src1], a);
	case IR_ADD: case IR_SUB:
		return sum_bits(bits[in->src1], bits[in->src2], 0);
	case IR_MUL:
		return sum_bits(bits[in->src1], bits[in->src2], 1);
	case IR_DIV:
		return bits[in->src1];
	case IR_MOD:
		return min_bits(bits[in->src1], bits[in->src2]);
	case IR_SELECT: {
		uint8_t a = bits[in->src1];
		uint8_t b = bits[in->src2];

		if (!a || !b) return 0;
		return a > b ? a : b;
	}
	case IR_LS: {
		uint8_t a = bits[in->src1];
		if (!a || f->defs[in->src2] != 1) return 0;
		IRInstr *k = opt->ir->instrs + f->def_at[in->src2];
		if (k->op != IR_CONST || k->imm64 < 0) return 0;
		uint64_t n = (uint64_t)a + (uint64_t)k->imm64;
		return (uint8_t)(n > 64 ? 64 : n);
	}
	default:
		return 0;
	}
}

void analyze_widths (Optimizer *opt, OptFn *f)
{
	IRFn *fn = f->fn;
	uint8_t *bits = arena_alloc(opt->ir->arena, fn->reg_count);

	memset(bits, 0, fn->reg_count);
	for (uint32_t i = 0; i < fn->count; i++) {
		IRInstr *in = opt->ir->instrs + fn->start + i;

		if (in->op == IR_NOP || in->dst == NO_REG) continue;
		if (f->defs[in->dst] != 1 || reg_addressed(fn, in->dst)) continue;
		bits[in->dst] = instr_bits(opt, f, in, bits);
	}
	fn->reg_bits = bits;
}
