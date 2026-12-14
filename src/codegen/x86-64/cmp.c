#include "codegen/x86-64/common.h"

#include <string.h>

static const char *comp_names[12] = {
	"e", "ne", "g", "ge", "l", "le",
	"e", "ne", "a", "ae", "b", "be"
};

static int cmp_mem_imm (X86Fn *f, IRInstr *i)
{
	uint32_t a = i->src1;
	uint8_t s = types[f->fn->reg_types[a]].size;

	if (f->regs[i->src2].cstate != VR_CONST) return 0;
	if (f->regs[a].cstate != VR_MEM && f->regs[a].cstate != VR_ALIAS) return 0;
	if (x86_phys_reg(f, a) >= 0) return 0;

	int64_t v = x86_const_ext(f, i->src2);
	if (s == 8 && v != (int32_t)v) return 0;
	if (s == 4) v = (int32_t)v;
	else if (s == 2) v = (int16_t)v;
	else if (s == 1) v = (int8_t)v;

	cg_printf(f->cg, "\tcmp%c $%lld, %d(%s)\n", x86_mem_suf[s],
			(long long)v, x86_slot_off(f, f->regs[a].slot), f->base);
	return 1;
}

static int test_zero_cmp (X86Fn *f, IRInstr *i)
{
	uint8_t s = types[i->data_type].size;
	uint64_t keep = f->pool;

	if (f->regs[i->src2].cstate != VR_CONST) return 0;
	if (x86_const_ext(f, i->src2)) return 0;
	if (types[f->fn->reg_types[i->src1]].size != s) return 0;
	if (f->regs[i->src1].cstate == VR_GLOBAL) return 0;

	int p = x86_phys_reg(f, i->src1);
	if (p < 0) {
		p = x86_grab(f);
		x86_load_reg(f, (uint8_t)p, i->src1);
	}
	cg_printf(f->cg, "\ttest%c %s, %s\n", x86_mem_suf[s],
			reg_name(p, s), reg_name(p, s));
	f->pool = keep;
	return 1;
}

static void write_cmp (X86Fn *f, IRInstr *i)
{
	uint64_t keep = f->pool;
	if (cmp_mem_imm(f, i)) return;
	if (test_zero_cmp(f, i)) return;

	int p = x86_phys_reg(f, i->src1);
	if (p < 0) {
		p = x86_grab(f);
		x86_load_reg(f, (uint8_t)p, i->src1);
	}
	x86_op_reg(f, "cmp", (uint8_t)p, i->src2, types[i->data_type].size);
	f->pool = keep;
}

static void make_cmp (X86Fn *f, IRInstr *i)
{
	int base = types[i->data_type].sign ? 0 : 6;
	const char *cc = comp_names[base + (i->op - IR_EQ)];

	write_cmp(f, i);
	uint8_t w = x86_work_reg(f, i->dst, 0);
	cg_printf(f->cg, "\tset%s %s\n\tmovzbl %s, %s\n",
			cc, reg_name(w, 1), reg_name(w, 1), reg_name(w, 4));
	x86_store_reg(f, w, i->dst);
}

static const uint8_t inv_cmp[6] = { 1, 0, 5, 4, 3, 2 };

static int fuses_with_next (X86Fn *f, IRInstr *i)
{
	IRInstr *end = f->cg->ir->instrs + f->fn->start + f->fn->count;
	IRInstr *n = x86_next_live(f, i, end);

	if (n == end) return 0;
	if (n->op != IR_JZ && n->op != IR_JNZ) return 0;
	return n->src1 == i->dst && f->regs[i->dst].uses == 1;
}

static void make_cmp_jump (X86Fn *f, IRInstr *cmp, IRInstr *jmp)
{
	int base = types[cmp->data_type].sign ? 0 : 6;
	int cc = cmp->op - IR_EQ;
	uint32_t at = (uint32_t)(jmp - (f->cg->ir->instrs + f->fn->start));

	if (jmp->op == IR_JZ) cc = inv_cmp[cc];
	write_cmp(f, cmp);
	if (f->ctx.edges[at].taken)
		cg_printf(f->cg, "\tj%s .LE%u\n", comp_names[base + cc], f->fn->start + at);
	else cg_printf(f->cg, "\tj%s .L%u\n", comp_names[base + cc], jmp->target);
}

static void select_move (X86Fn *f, IRInstr *sel, const char *yes, const char *no)
{
	int pa = x86_phys_reg(f, sel->src1);
	int pb = x86_phys_reg(f, sel->src2);
	int pd = x86_phys_reg(f, sel->dst);

	if (pd >= 0 && pd == pb) {
		uint8_t r = pa >= 0 ? (uint8_t)pa : x86_grab(f);
		if (pa < 0) x86_load_reg_keep_flags(f, r, sel->src1);
		x86_clobber(f, (uint8_t)pd);
		cg_printf(f->cg, "\tcmov%s %s, %s\n", yes, reg_name(r, 8), reg_name(pd, 8));
		return;
	}
	uint8_t w = x86_work_reg(f, sel->dst, 0);
	x86_load_reg_keep_flags(f, w, sel->src1);

	uint8_t r = pb >= 0 ? (uint8_t)pb : x86_grab(f);
	if (pb < 0) x86_load_reg_keep_flags(f, r, sel->src2);
	cg_printf(f->cg, "\tcmov%s %s, %s\n", no, reg_name(r, 8), reg_name(w, 8));
	x86_store_reg(f, w, sel->dst);
}

static void make_cmp_select (X86Fn *f, IRInstr *cmp, IRInstr *sel)
{
	int base = types[cmp->data_type].sign ? 0 : 6;
	int cc = cmp->op - IR_EQ;

	f->busy |= x86_home_bit(f, sel->src1) | x86_home_bit(f, sel->src2) | x86_home_bit(f, sel->dst);
	write_cmp(f, cmp);
	select_move(f, sel, comp_names[base + cc], comp_names[base + inv_cmp[cc]]);
}

int x86_make_cmp_instr (X86Fn *f, IRInstr *i)
{
	IRInstr *end = f->cg->ir->instrs + f->fn->start + f->fn->count;
	IRInstr *n = x86_next_live(f, i, end);

	if (n != end && fuses_with_next(f, i)) {
		make_cmp_jump(f, i, n);
		return (int)(n - i) + 1;
	}
	if (n != end && n->op == IR_SELECT && n->cond == i->dst
			&& f->regs[i->dst].uses == 1) {
		make_cmp_select(f, i, n);
		return (int)(n - i) + 1;
	}
	make_cmp(f, i);
	return 1;
}

static void test_zero (X86Fn *f, uint32_t vreg)
{
	int p = x86_phys_reg(f, vreg);
	uint8_t s = types[f->fn->reg_types[vreg]].size;
	uint64_t keep = f->pool;

	if (f->regs[vreg].cstate == VR_CONST) {
		uint8_t t = x86_grab(f);
		x86_load_reg(f, t, vreg);
		cg_printf(f->cg, "\ttest%c %s, %s\n", x86_mem_suf[s],
				reg_name(t, s), reg_name(t, s));
		f->pool = keep;
		return;
	}
	if (f->regs[vreg].cstate == VR_GLOBAL) {
		IRGlobal *g = f->cg->ir->globals + f->regs[vreg].cval;
		cg_printf(f->cg, "\tcmp%c $0, %s(%%rip)\n", x86_mem_suf[s], g->sym);
		return;
	}
	if (p >= 0) cg_printf(f->cg, "\ttest%c %s, %s\n", x86_mem_suf[s],
			reg_name(p, s), reg_name(p, s));
	else cg_printf(f->cg, "\tcmp%c $0, %d(%s)\n", x86_mem_suf[s],
			x86_slot_off(f, f->regs[vreg].slot), f->base);
}

int x86_const_jump (X86Fn *f, IRInstr *i)
{
	if (i->op != IR_JZ && i->op != IR_JNZ) return 0;
	if (f->regs[i->src1].cstate != VR_CONST) return 0;
	return (x86_const_ext(f, i->src1) != 0) == (i->op == IR_JNZ);
}

void x86_make_jump (X86Fn *f, IRInstr *i)
{
	CodeGen *c = f->cg;

	if (i->op == IR_LABEL) {
		cg_printf(c, ".L%u:\n", i->target);
		return;
	}
	if (i->op == IR_JMP) {
		x86_make_edge(f, f->at, 1);
		cg_printf(c, "\tjmp .L%u\n", i->target);
		return;
	}
	if (f->regs[i->src1].cstate == VR_CONST) {
		if (!x86_const_jump(f, i)) return;
		x86_make_edge(f, f->at, 1);
		cg_printf(c, "\tjmp .L%u\n", i->target);
		return;
	}
	test_zero(f, i->src1);
	if (f->ctx.edges[f->at].taken)
		cg_printf(c, "\t%s .LE%u\n", i->op == IR_JZ ? "je" : "jne", f->fn->start + f->at);
	else cg_printf(c, "\t%s .L%u\n", i->op == IR_JZ ? "je" : "jne", i->target);
}

void x86_make_jump_table (X86Fn *f, IRInstr *i)
{
	CodeGen *c = f->cg;
	int p = x86_phys_reg(f, i->src1);
	uint8_t base = x86_grab(f);

	cg_printf(c, "\tleaq .LJT%u(%%rip), %s\n", i->target, reg_name(base, 8));
	if (p >= 0) {
		cg_printf(c, "\tjmp *(%s,%s,8)\n", reg_name(base, 8), reg_name((uint8_t)p, 8));
		return;
	}
	uint8_t idx = x86_grab(f);

	x86_load_reg64(f, idx, i->src1);
	cg_printf(c, "\tjmp *(%s,%s,8)\n", reg_name(base, 8), reg_name(idx, 8));
}

void x86_make_jump_tables (CodeGen *c)
{
	IR *ir = c->ir;
	int printed = 0;
	uint8_t *live = arena_alloc(ir->arena, ir->jtable_count ? ir->jtable_count : 1);

	memset(live, 0, ir->jtable_count ? ir->jtable_count : 1);
	for (uint32_t i = 0; i < ir->instr_count; i++)
		if (ir->instrs[i].op == IR_JMP_TBL) live[ir->instrs[i].target] = 1;
	for (uint32_t i = 0; i < ir->jtable_count; i++) {
		IRJumpTable *jt = ir->jtables + i;

		if (!live[i]) continue;
		if (!printed) {
			printed = 1;
			cg_printf(c, "\t.section .data.rel.ro,\"aw\"\n");
		}
		cg_printf(c, "\t.balign 8\n.LJT%u:\n", i);
		for (uint32_t k = 0; k < jt->count; k++)
			cg_printf(c, "\t.quad .L%u\n", jt->labels[k]);
	}
}

void x86_make_select (X86Fn *f, IRInstr *i)
{
	test_zero(f, i->cond);
	select_move(f, i, "ne", "e");
}

static int cmp_fused (X86Fn *f, IRInstr *i)
{
	IRInstr *end = f->cg->ir->instrs + f->fn->start + f->fn->count;
	IRInstr *n = x86_next_live(f, i, end);

	if (n == end) return 0;
	if (fuses_with_next(f, i)) return 1;
	return n->op == IR_SELECT && n->cond == i->dst && f->regs[i->dst].uses == 1;
}


uint32_t x86_cmp_scratch (X86Fn *f, IRInstr *i, const int8_t *h)
{
	uint32_t need = (uint32_t)(h[SC_SRC1] < 0) + x86_op_reg_tmp(f, i->src2, types[i->data_type].size);

	if (cmp_fused(f, i) || h[SC_DST] != VR_SPILL) return need;
	return need + 1;
}

uint32_t x86_select_scratch (X86Fn *f, IRInstr *i, const int8_t *h)
{
	int8_t d = h[SC_DST];
	uint32_t need;

	if (d >= 0 && d == h[SC_SRC2]) need = h[SC_SRC1] < 0;
	else need = (d < 0) + (h[SC_SRC2] < 0);

	if (need == 0 && f->regs[i->cond].cstate == VR_CONST) need = 1;
	return need;
}
