#include "ir/opts/common.h"

#include <string.h>

#define LOOP_MAX_CHAINS 8

typedef struct LoopInfo {
	uint32_t start;
	uint32_t latch;
	uint32_t pre;
} LoopInfo;

typedef struct Chain {
	uint32_t add;
	uint32_t mul;
	uint32_t base;
	uint32_t scale;
	uint32_t addr;
} Chain;

typedef struct LoopCtx {
	OptFn *f;
	IR *ir;
	IRFn *fn;
	IRInstr *code;
	LoopInfo l;
	uint32_t fnidx;
	uint32_t iv;
	uint32_t inc;
	uint32_t init;
	Chain chains[LOOP_MAX_CHAINS];
	uint32_t chain_count;
} LoopCtx;

static uint32_t label_pos (IRInstr *code, uint32_t count, uint32_t label)
{
	for (uint32_t i = 0; i < count; i++)
		if (code[i].op == IR_LABEL && code[i].target == label) return i;
	return UINT32_MAX;
}

static int find_loop (IR *ir, IRFn *fn, LoopInfo *l)
{
	IRInstr *code = ir->instrs + fn->start;

	for (uint32_t i = 0; i < fn->count; i++) {
		IRInstr *in = code + i;

		if (in->op != IR_JMP && in->op != IR_JZ && in->op != IR_JNZ) continue;
		uint32_t bp = label_pos(code, fn->count, in->target);
		if (bp == UINT32_MAX || bp >= i) continue;

		uint32_t hlabel = NO_LABEL;
		for (uint32_t j = i; j-- > 0;)
			if (code[j].op == IR_LABEL) {
				hlabel = code[j].target;
				break;
			}
		if (hlabel == NO_LABEL) continue;
		uint32_t hp = UINT32_MAX;
		for (uint32_t j = bp; j-- > 0;)
			if (code[j].op == IR_JMP && code[j].target == hlabel) {
				hp = j;
				break;
			}

		if (hp == UINT32_MAX) continue;
		l->start = bp + 1;
		l->latch = i;
		l->pre = hp;
		return 1;
	}
	return 0;
}

static int inside (LoopCtx *c, uint32_t reg)
{
	if (reg == NO_REG || c->f->defs[reg] != 1) return 0;
	uint32_t at = c->f->def_at[reg];
	return at >= c->fn->start + c->l.start
			&& at <= c->fn->start + c->l.latch;
}

static int invariant (LoopCtx *c, uint32_t reg, int depth)
{
	if (reg == NO_REG || !c->f->defs[reg]) return 1;
	if (c->f->defs[reg] != 1) return 0;
	if (!inside(c, reg)) return 1;
	if (depth >= 4) return 0;
	IRInstr *in = c->ir->instrs + c->f->def_at[reg];
	if (in->op != IR_CONST && in->op != IR_ADDR_LOCAL
			&& in->op != IR_ADDR_GLOBAL && in->op != IR_MOVE) return 0;
	if (in->src1 != NO_REG && !invariant(c, in->src1, depth + 1)) return 0;
	if (in->src2 != NO_REG && !invariant(c, in->src2, depth + 1)) return 0;
	return 1;
}

static int find_iv (LoopCtx *c)
{
	for (uint32_t i = c->l.start; i <= c->l.latch; i++) {
		IRInstr *in = c->code + i;

		if (in->op != IR_ADD || in->dst == NO_REG || in->dst != in->src1) continue;
		if (reg_addressed(c->fn, in->dst) || !invariant(c, in->src2, 0)) continue;
		uint32_t init = UINT32_MAX;
		for (uint32_t j = c->l.pre; j-- > 0;)
			if (c->code[j].dst == in->dst) { init = j; break; }
		if (init == UINT32_MAX) continue;
		c->iv = in->dst;
		c->inc = i;
		c->init = c->code[init].dst;
		return 1;
	}
	return 0;
}

static uint32_t mul_def (LoopCtx *c, uint32_t reg)
{
	if (!inside(c, reg)) return UINT32_MAX;
	uint32_t at = c->f->def_at[reg];
	for (int k = 0; k < 4; k++) {
		IRInstr *in = c->ir->instrs + at;

		if (in->op == IR_MUL) return at - c->fn->start;
		if (in->op != IR_MOVE || c->f->uses[in->dst] != 1) return UINT32_MAX;
		reg = in->src1;
		if (!inside(c, reg)) return UINT32_MAX;
		at = c->f->def_at[reg];
	}
	return UINT32_MAX;
}

static int same_scale (LoopCtx *c, uint32_t a, uint32_t b)
{
	if (a == b) return 1;
	if (!inside(c, a) || !inside(c, b)) return 0;
	IRInstr *ia = c->ir->instrs + c->f->def_at[a];
	IRInstr *ib = c->ir->instrs + c->f->def_at[b];
	if (ia->op != IR_CONST || ib->op != IR_CONST) return 0;
	return norm_val((uint64_t)ia->imm64, c->fn->reg_types[a])
			== norm_val((uint64_t)ib->imm64, c->fn->reg_types[b]);
}

static int ptr_use (LoopCtx *c, uint32_t reg)
{
	for (uint32_t i = c->l.start; i <= c->l.latch; i++) {
		IRInstr *in = c->code + i;

		if ((in->op == IR_LD_PTR || in->op == IR_STR_PTR)
				&& in->src1 == reg) return 1;
	}
	return 0;
}

static int add_chain (LoopCtx *c, uint32_t i, uint32_t mi, uint32_t mreg)
{
	IRInstr *add = c->code + i;
	IRInstr *mul = c->code + mi;

	if (add->dst == NO_REG || add->dst == c->iv) return 0;
	if (!ptr_use(c, add->dst)) return 0;
	if (mul->src1 != c->iv && mul->src2 != c->iv) return 0;

	uint32_t scale = mul->src1 == c->iv ? mul->src2 : mul->src1;
	if (!invariant(c, scale, 0)) return 0;
	if (c->chain_count && !same_scale(c, scale, c->chains[0].scale)) return 0;
	if (add->src1 != mreg && add->src2 != mreg) return 0;

	uint32_t base = add->src1 == mreg ? add->src2 : add->src1;
	if (base == NO_REG || !invariant(c, base, 0)) return 0;
	if (c->chain_count >= LOOP_MAX_CHAINS) return 0;

	Chain *ch = c->chains + c->chain_count++;
	ch->add = i;
	ch->mul = mi;
	ch->base = base;
	ch->scale = scale;
	ch->addr = add->dst;
	return 1;
}

static void find_chains (LoopCtx *c)
{
	for (uint32_t i = c->l.start; i <= c->l.latch; i++) {
		IRInstr *add = c->code + i;

		if (add->op != IR_ADD || add->dst == NO_REG) continue;
		uint32_t mi = mul_def(c, add->src1);
		if (mi != UINT32_MAX) add_chain(c, i, mi, add->src1);
		else {
			mi = mul_def(c, add->src2);
			if (mi != UINT32_MAX) add_chain(c, i, mi, add->src2);
		}
	}
}

static void ins_at (LoopCtx *c, uint32_t at, IRInstr in)
{
	IR *ir = c->ir;

	at += c->fn->start;
	if (ir->instr_count == ir->instr_cap) {
		uint32_t cap = ir->instr_cap << 1;

		ir->instrs = arena_realloc_block(ir->arena, ir->instrs,
				ir->instr_cap * sizeof(IRInstr), cap * sizeof(IRInstr));
		ir->instr_cap = cap;
	}
	memmove(ir->instrs + at + 1, ir->instrs + at,
			(size_t)(ir->instr_count - at) * sizeof(IRInstr));
	ir->instrs[at] = in;
	ir->instr_count++;
	c->fn->count++;
	for (uint32_t j = c->fnidx + 1; j < ir->fn_count; j++) ir->fns[j].start++;
	c->code = ir->instrs + c->fn->start;
}

static uint32_t collect_hoist (LoopCtx *c, uint32_t reg, IRInstr *out, uint32_t n)
{
	if (n >= 4 || !inside(c, reg)) return n;
	IRInstr in = c->ir->instrs[c->f->def_at[reg]];
	if (in.op != IR_CONST && in.op != IR_ADDR_LOCAL
			&& in.op != IR_ADDR_GLOBAL && in.op != IR_MOVE) return n;
	if (in.src1 != NO_REG && inside(c, in.src1)) return n;
	if (in.src2 != NO_REG && inside(c, in.src2)) return n;
	kill_instr(c->ir->instrs + c->f->def_at[reg]);
	out[n++] = in;
	return n;
}

static int hoist_ok (LoopCtx *c, uint32_t reg)
{
	if (!inside(c, reg)) return 1;
	IRInstr *in = c->ir->instrs + c->f->def_at[reg];
	if (in->op != IR_CONST && in->op != IR_ADDR_LOCAL
			&& in->op != IR_ADDR_GLOBAL && in->op != IR_MOVE) return 0;
	if (in->src1 != NO_REG && inside(c, in->src1)) return 0;
	if (in->src2 != NO_REG && inside(c, in->src2)) return 0;
	return 1;
}

static int apply (LoopCtx *c)
{
	Chain *first = c->chains;
	IRInstr in[4];
	IRInstr mul = c->code[first->mul];
	IRInstr add = c->code[first->add];
	IRInstr upd = {
		.dst = first->addr, .src1 = first->addr,
		.src2 = first->scale, .op = IR_ADD,
		.data_type = c->fn->reg_types[first->addr]
	};
	uint32_t n = 0;

	if (!hoist_ok(c, first->base) || !hoist_ok(c, first->scale)) return 0;
	n = collect_hoist(c, first->base, in, n);
	n = collect_hoist(c, first->scale, in, n);
	mul.src1 = c->init;
	mul.src2 = first->scale;
	add.src1 = first->base;
	add.src2 = mul.dst;
	for (uint32_t k = 0; k < c->chain_count; k++) {
		IRInstr *a = c->code + c->chains[k].add;

		if (a->dst == first->addr) {
			kill_instr(a);
			continue;
		}
		a->op = IR_MOVE;
		a->src1 = first->addr;
		a->src2 = NO_REG;
		a->imm64 = 0;
		a->data_type = c->fn->reg_types[a->dst];
	}
	ins_at(c, c->inc + 1, upd);
	ins_at(c, c->l.pre, add);
	ins_at(c, c->l.pre, mul);
	for (uint32_t k = n; k-- > 0;) ins_at(c, c->l.pre, in[k]);
	return 1;
}

int opt_loops (Optimizer *opt, OptFn *f)
{
	LoopCtx c = {
		.f = f, .ir = opt->ir, .fn = f->fn,
		.code = opt->ir->instrs + f->fn->start
	};

	c.fnidx = (uint32_t)(f->fn - opt->ir->fns);
	if (!find_loop(opt->ir, f->fn, &c.l)) return 0;
	if (!find_iv(&c)) return 0;
	find_chains(&c);
	if (!c.chain_count) return 0;
	return apply(&c);
}
