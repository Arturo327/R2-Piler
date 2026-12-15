#include "codegen/x86-64/common.h"

void x86_fload (X86Fn *f, uint8_t x, uint32_t vreg)
{
	TypeId t = f->fn->reg_types[vreg];
	const char *suf = types[type_unconst_of(t)].size == 4 ? "ss" : "sd";
	int p = x86_phys_xmm(f, vreg);

	x86_clobber(f, (uint8_t)(X86_XMM_BASE + x));
	if (p == x) return;
	if (p >= 0) {
		cg_printf(f->cg, "\tmovaps %%xmm%d, %%xmm%u\n", p, x);
		return;
	}
	cg_printf(f->cg, "\tmov%s %d(%s), %%xmm%u\n", suf,
			x86_slot_off(f, f->regs[vreg].slot), f->base, x);
}

void x86_fstore (X86Fn *f, uint8_t x, uint32_t vreg)
{
	TypeId t = f->fn->reg_types[vreg];
	const char *suf = types[type_unconst_of(t)].size == 4 ? "ss" : "sd";
	int p = x86_phys_xmm(f, vreg);

	if (!f->regs[vreg].uses) return;
	if (p >= 0) {
		x86_clobber(f, (uint8_t)(X86_XMM_BASE + p));
		if (p != x) cg_printf(f->cg, "\tmovaps %%xmm%u, %%xmm%d\n", x, p);
		return;
	}
	cg_printf(f->cg, "\tmov%s %%xmm%u, %d(%s)\n", suf, x,
			x86_slot_off(f, f->regs[vreg].slot), f->base);
}

void x86_make_fmove (X86Fn *f, IRInstr *i)
{
	Reg *d = f->regs + i->dst;
	Reg *s = f->regs + i->src1;
	int pd = x86_phys_xmm(f, i->dst);

	if (pd < 0 && x86_phys_xmm(f, i->src1) < 0 && d->slot && d->slot == s->slot)
		return;
	x86_fload(f, pd >= 0 ? (uint8_t)pd : X86_FSCR0, i->src1);
	if (pd < 0) x86_fstore(f, X86_FSCR0, i->dst);
}

void x86_make_farith (X86Fn *f, IRInstr *i)
{
	const char *suf = types[type_unconst_of(i->data_type)].size == 4 ? "ss" : "sd";
	const char *op;

	switch (i->op)
	{
	case IR_ADD: op = "add"; break;
	case IR_SUB: op = "sub"; break;
	case IR_MUL: op = "mul"; break;
	default: op = "div"; break;
	}
	int pb = x86_phys_xmm(f, i->src2);
	int pd = x86_phys_xmm(f, i->dst);
	uint8_t w = (pd >= 0 && pd != pb) ? (uint8_t)pd : X86_FSCR0;

	x86_fload(f, w, i->src1);
	if (pb >= 0)
		cg_printf(f->cg, "\t%s%s %%xmm%d, %%xmm%u\n", op, suf, pb, w);
	else cg_printf(f->cg, "\t%s%s %d(%s), %%xmm%u\n", op, suf,
			x86_slot_off(f, f->regs[i->src2].slot), f->base, w);
	x86_fstore(f, w, i->dst);
}

void x86_make_fneg (X86Fn *f, IRInstr *i)
{
	int narrow = types[type_unconst_of(i->data_type)].size == 4;
	int pd = x86_phys_xmm(f, i->dst);
	uint8_t w = pd >= 0 ? (uint8_t)pd : X86_FSCR0;

	x86_fload(f, w, i->src1);
	x86_clobber(f, (uint8_t)(X86_XMM_BASE + X86_FSCR1));
	cg_printf(f->cg, "\tpcmpeqd %%xmm15, %%xmm15\n");
	if (narrow) cg_printf(f->cg, "\tpslld $31, %%xmm15\n\txorps %%xmm15, %%xmm%u\n", w);
	else cg_printf(f->cg, "\tpsllq $63, %%xmm15\n\txorpd %%xmm15, %%xmm%u\n", w);
	x86_fstore(f, w, i->dst);
}

static uint8_t fcmp_flags (X86Fn *f, IRInstr *i, const char *suf)
{
	int pa = x86_phys_xmm(f, i->src1);
	int pb = x86_phys_xmm(f, i->src2);
	uint8_t a = pa >= 0 ? (uint8_t)pa : X86_FSCR0;

	if (pa < 0) x86_fload(f, a, i->src1);
	if (pb >= 0)
		cg_printf(f->cg, "\tucomi%s %%xmm%d, %%xmm%u\n", suf, pb, a);
	else cg_printf(f->cg, "\tucomi%s %d(%s), %%xmm%u\n", suf,
			x86_slot_off(f, f->regs[i->src2].slot), f->base, a);
	return a;
}

void x86_make_fcmp (X86Fn *f, IRInstr *i)
{
	const char *suf = types[type_unconst_of(i->data_type)].size == 4 ? "ss" : "sd";
	uint8_t w = x86_work_reg(f, i->dst, 0);
	const char *wl = reg_name(w, 1);
	int pf = i->op == IR_EQ || i->op == IR_NE || i->op == IR_LT || i->op == IR_LE;

	fcmp_flags(f, i, suf);
	switch (i->op)
	{
	case IR_EQ: cg_printf(f->cg, "\tsete %s\n", wl); break;
	case IR_NE: cg_printf(f->cg, "\tsetne %s\n", wl); break;
	case IR_LT: cg_printf(f->cg, "\tsetb %s\n", wl); break;
	case IR_LE: cg_printf(f->cg, "\tsetbe %s\n", wl); break;
	case IR_GT: cg_printf(f->cg, "\tseta %s\n", wl); break;
	default: cg_printf(f->cg, "\tsetae %s\n", wl); break;
	}
	if (pf) {
		uint8_t t = x86_grab(f);
		const char *tl = reg_name(t, 1);

		if (i->op == IR_NE)
			cg_printf(f->cg, "\tsetp %s\n\torb %s, %s\n", tl, tl, wl);
		else cg_printf(f->cg, "\tsetnp %s\n\tandb %s, %s\n", tl, tl, wl);
	}
	cg_printf(f->cg, "\tmovzbl %s, %s\n", wl, reg_name(w, 4));
	x86_store_reg(f, w, i->dst);
}

static void cvt_f2f (X86Fn *f, IRInstr *i)
{
	TypeId dst = f->fn->reg_types[i->dst];
	TypeId src = f->fn->reg_types[i->src1];

	x86_fload(f, X86_FSCR0, i->src1);
	if (types[type_unconst_of(src)].size != types[type_unconst_of(dst)].size) {
		if (types[type_unconst_of(src)].size == 4)
			cg_printf(f->cg, "\tcvtss2sd %%xmm14, %%xmm14\n");
		else cg_printf(f->cg, "\tcvtsd2ss %%xmm14, %%xmm14\n");
	}
	x86_fstore(f, X86_FSCR0, i->dst);
}

static void cvt_i2f (X86Fn *f, IRInstr *i)
{
	TypeId src = f->fn->reg_types[i->src1];
	const char *suf = types[type_unconst_of(i->data_type)].size == 4 ? "ss" : "sd";
	uint8_t g = x86_grab(f);
	int wide = !types[src].sign && types[src].size == 8;

	x86_load_reg64(f, g, i->src1);
	x86_clobber(f, (uint8_t)(X86_XMM_BASE + X86_FSCR0));
	if (!wide) {
		cg_printf(f->cg, "\tcvtsi2%sq %s, %%xmm14\n", suf, reg_name(g, 8));
		x86_fstore(f, X86_FSCR0, i->dst);
		return;
	}
	uint8_t h = x86_grab(f);
	cg_printf(f->cg, "\ttestq %s, %s\n\tjs 1f\n", reg_name(g, 8), reg_name(g, 8));
	cg_printf(f->cg, "\tcvtsi2%sq %s, %%xmm14\n\tjmp 2f\n1:\n", suf, reg_name(g, 8));
	cg_printf(f->cg, "\tmovq %s, %s\n\tshrq $1, %s\n\tandl $1, %s\n\torq %s, %s\n",
			reg_name(g, 8), reg_name(h, 8), reg_name(h, 8), reg_name(g, 4),
			reg_name(h, 8), reg_name(g, 8));
	cg_printf(f->cg, "\tcvtsi2%sq %s, %%xmm14\n\tadd%s %%xmm14, %%xmm14\n2:\n",
			suf, reg_name(g, 8), suf);
	x86_fstore(f, X86_FSCR0, i->dst);
}

static void load_bias (X86Fn *f, const char *suf, uint8_t h)
{
	if (suf[1] == 's')
		cg_printf(f->cg, "\tmovl $0x5f000000, %s\n\tmovd %s, %%xmm15\n",
				reg_name(h, 4), reg_name(h, 4));
	else cg_printf(f->cg, "\tmovabsq $0x43e0000000000000, %s\n\tmovq %s, %%xmm15\n",
			reg_name(h, 8), reg_name(h, 8));
}

static void cvt_f2i (X86Fn *f, IRInstr *i)
{
	TypeId dst = f->fn->reg_types[i->dst];
	const char *suf = types[type_unconst_of(f->fn->reg_types[i->src1])].size == 4
			? "ss" : "sd";
	uint8_t w = x86_work_reg(f, i->dst, 0);
	const char *wn = reg_name(w, 8);
	int wide = !types[dst].sign && types[dst].size == 8;

	x86_fload(f, X86_FSCR0, i->src1);
	if (!wide) {
		cg_printf(f->cg, "\tcvtt%s2siq %%xmm14, %s\n", suf, wn);
		x86_store_reg(f, w, i->dst);
		return;
	}
	uint8_t h = x86_grab(f);
	load_bias(f, suf, h);
	cg_printf(f->cg, "\tucomi%s %%xmm15, %%xmm14\n\tjb 1f\n", suf);
	cg_printf(f->cg, "\tsub%s %%xmm15, %%xmm14\n", suf);
	cg_printf(f->cg, "\tcvtt%s2siq %%xmm14, %s\n\tbtsq $63, %s\n\tjmp 2f\n1:\n", suf, wn, wn);
	cg_printf(f->cg, "\tcvtt%s2siq %%xmm14, %s\n2:\n", suf, wn);
	x86_store_reg(f, w, i->dst);
}

void x86_make_cvt (X86Fn *f, IRInstr *i)
{
	TypeId dst = f->fn->reg_types[i->dst];
	TypeId src = f->fn->reg_types[i->src1];
	int df = type_is_float(dst), sf = type_is_float(src);

	if (df && sf) cvt_f2f(f, i);
	else if (sf) cvt_f2i(f, i);
	else if (df) cvt_i2f(f, i);
	else x86_make_move(f, i);
}

uint32_t x86_fcvt_scratch (IRFn *fn, IRInstr *i, const int8_t *h)
{
	TypeId dst = fn->reg_types[i->dst];
	TypeId src = fn->reg_types[i->src1];
	int df = type_is_float(dst), sf = type_is_float(src);

	if (df && sf) return 0;
	if (df) return (!types[src].sign && types[src].size == 8) ? 2 : 1;
	return (uint32_t)(h[SC_DST] < 0)
			+ (uint32_t)(!types[dst].sign && types[dst].size == 8);
}

void x86_make_fstack_arg (X86Fn *f, IRInstr *arg, uint32_t off, int tail)
{
	uint32_t base = tail ? (f->frame ? f->frame + 8 : 8) : 0;
	TypeId t = f->fn->reg_types[arg->src1];
	const char *suf = types[type_unconst_of(t)].size == 4 ? "ss" : "sd";
	int p = x86_phys_xmm(f, arg->src1);
	uint8_t x = p >= 0 ? (uint8_t)p : X86_FSCR1;

	if (p < 0) x86_fload(f, x, arg->src1);
	cg_printf(f->cg, "\tmov%s %%xmm%u, %u(%s)\n", suf, x, base + off,
			tail ? f->base : "%rsp");
}

void x86_make_fstack_param (X86Fn *f, IRInstr *p, uint32_t off)
{
	uint32_t at = (f->frame ? f->frame + 8 : 8) + off;
	const char *suf = types[type_unconst_of(p->data_type)].size == 4 ? "ss" : "sd";
	int x = x86_phys_xmm(f, p->dst);

	if (!f->regs[p->dst].uses) return;
	if (x >= 0) {
		x86_clobber(f, (uint8_t)(X86_XMM_BASE + x));
		cg_printf(f->cg, "\tmov%s %u(%s), %%xmm%d\n", suf, at, f->base, x);
		return;
	}
	cg_printf(f->cg, "\tmov%s %u(%s), %%xmm15\n", suf, at, f->base);
	cg_printf(f->cg, "\tmov%s %%xmm15, %d(%s)\n", suf,
			x86_slot_off(f, f->regs[p->dst].slot), f->base);
}

int x86_abi_slot (IRFn *fn, IRInstr *first, uint32_t k, uint32_t *reg, uint32_t *off)
{
	uint32_t gp = 0, sse = 0, stack = 0;

	for (uint32_t i = 0; i <= k; i++) {
		IRInstr *in = first + i;
		TypeId t = in->op == IR_PARAM ? in->data_type
			: (in->src1 < fn->reg_count ? fn->reg_types[in->src1] : TYPE_i64);
		int fp = type_is_float(t);

		if (fp && sse < X86_SSE_ARG_MAX) {
			if (i == k) { *reg = sse; return XA_SSE; }
			sse++;
		} else if (!fp && gp < X86_ARG_REG_MAX) {
			if (i == k) { *reg = gp; return XA_GP; }
			gp++;
		} else {
			if (i == k) { *off = stack * 8; return XA_STACK; }
			stack++;
		}
	}
	return XA_STACK;
}

static IRInstr *group_start (X86Fn *f, IRInstr *in, uint8_t op)
{
	IRInstr *first = in;

	while (first > f->cg->ir->instrs + f->fn->start && (first - 1)->op == op)
		first--;
	return first;
}

int x86_abi_kind (X86Fn *f, IRInstr *in, uint32_t *reg, uint32_t *off)
{
	IRInstr *first = in;
	uint32_t k = in->target;

	while (first > f->cg->ir->instrs + f->fn->start && (first - 1)->op == in->op)
		first--;
	return x86_abi_slot(f->fn, first, k, reg, off);
}

uint32_t x86_call_stack_bytes (X86Fn *f, IRInstr *call)
{
	IRInstr *first = group_start(f, call, IR_ARG);
	uint32_t bytes = 0;

	for (uint32_t k = 0; k < call->argc; k++) {
		uint32_t reg = 0, off = 0;

		if (x86_abi_slot(f->fn, first, k, &reg, &off) == XA_STACK
				&& off + 8 > bytes)
			bytes = off + 8;
	}
	return bytes;
}

uint32_t x86_call_sse_count (X86Fn *f, IRInstr *call)
{
	IRInstr *first = group_start(f, call, IR_ARG);
	uint32_t count = 0;

	for (uint32_t k = 0; k < call->argc; k++) {
		uint32_t reg = 0, off = 0;

		if (x86_abi_slot(f->fn, first, k, &reg, &off) == XA_SSE) count++;
	}
	return count;
}
