#include "codegen/x86-64/common.h"

static const char *asm_size_name[9] =
{
	[1] = ".byte",
	[2] = ".word",
	[4] = ".long",
	[8] = ".quad"
};

static void make_global_image (CodeGen *c, IRGlobal *g)
{
	uint32_t size = types[g->type].size;

	cg_printf(c, "\n");
	for (uint32_t j = 0; j < size; j += 32) {
		uint32_t n = size - j < 32 ? size - j : 32;

		cg_printf(c, "\t.byte ");
		for (uint32_t k = 0; k < n; k++) {
			if (k) cg_printf(c, ", ");
			cg_printf(c, "%u", (unsigned)g->image[j + k]);
		}
		cg_printf(c, "\n");
	}
}

static void make_global_data (CodeGen *c, uint32_t i)
{
	IRGlobal *g = c->ir->globals + i;
	uint32_t size = types[g->type].size;

	cg_printf(c, "\t%s %s\n\t.balign %u\n%s:\t", g->is_pub ? ".globl" : ".local",
			g->sym, type_align(g->type), g->sym);
	if (g->init_kind == IR_INIT_STR) {
		cg_printf(c, ".quad .LC%u\n", g->init_ref);
		return;
	}
	if (g->init_kind == IR_INIT_ADDR) {
		IRGlobal *ref = c->ir->globals + g->init_ref;

		cg_printf(c, ".quad %s\n", ref->sym);
		return;
	}
	if (g->init_kind == IR_INIT_FN) {
		cg_printf(c, ".quad %s\n", c->ir->fns[g->init_ref].sym);
		return;
	}
	if (g->init_kind == IR_INIT_IMAGE) {
		make_global_image(c, g);
		return;
	}
	if (g->init_kind == IR_INIT_TABLE) {
		for (uint32_t k = 0; k < g->table_count; k++) {
			uint32_t fn = g->table[k];

			cg_printf(c, "%s.quad ", k ? "\t" : "");
			if (fn == NO_REG || fn >= c->ir->fn_count) cg_printf(c, "0");
			else cg_printf(c, "%s", c->ir->fns[fn].sym);
			cg_printf(c, "\n");
		}
		return;
	}
	cg_printf(c, "%s ", asm_size_name[size]);

	if (types[g->type].sign) cg_printf(c, "%lld\n", (long long)g->init);
	else cg_printf(c, "%llu\n", (unsigned long long)g->init);
}

static void make_global_bss (CodeGen *c, uint32_t i)
{
	IRGlobal *g = c->ir->globals + i;
	uint32_t size = types[g->type].size;

	cg_printf(c, "\t%s %s\n\t.balign %u\n%s:\t", g->is_pub ? ".globl" : ".local",
			g->sym, type_align(g->type), g->sym);
	cg_printf(c, ".zero %u\n", size);
}

void x86_make_globals (CodeGen *c)
{
	IR *ir = c->ir;
	int printed = 0;

	for (uint32_t i = 0; i < ir->global_count; i++) {
		if (ir->globals[i].is_extern || !ir->globals[i].has_init) continue;
		if (!printed) {
			printed = 1;
			cg_printf(c, "\t.section .data\n");
		}
		make_global_data(c, i);
	}
	printed = 0;
	for (uint32_t i = 0; i < ir->global_count; i++) {
		if (ir->globals[i].is_extern || ir->globals[i].has_init) continue;
		if (!printed) {
			printed = 1;
			cg_printf(c, "\t.section .bss\n");
		}
		make_global_bss(c, i);
	}
	if (ir->fns[ir->init_fn].count > 1)
		cg_printf(c, "\t.comm __r2_init_guard_%s,1,1\n", ir->mod);
}

void x86_make_ld_global (X86Fn *f, IRInstr *i)
{
	CodeGen *c = f->cg;
	IRGlobal *g = c->ir->globals + i->target;
	int p = x86_phys_reg(f, i->dst);
	uint8_t w = p >= 0 ? (uint8_t)p : x86_grab(f);
	uint8_t size;
	const char *op = x86_load_op(g->type, &size);

	x86_clobber(f, w);
	cg_printf(c, "\t%s %s(%%rip), %s\n", op, g->sym, reg_name(w, size));
	if (p < 0) x86_store_reg(f, w, i->dst);
}

void x86_make_str_global (X86Fn *f, IRInstr *i)
{
	CodeGen *c = f->cg;
	IRGlobal *g = c->ir->globals + i->target;
	uint8_t s = types[g->type].size;
	int p = x86_phys_reg(f, i->src1);

	if (f->regs[i->src1].cstate == VR_CONST) {
		int64_t v = x86_const_ext(f, i->src1);

		if (s == 8 && v != (int32_t)v) {
			uint8_t w = x86_grab(f);
			cg_printf(c, "\tmovabsq $0x%llx, %s\n",
					(unsigned long long)v, reg_name(w, 8));
			cg_printf(c, "\tmovq %s, %s(%%rip)\n", reg_name(w, 8), g->sym);
			return;
		}
		if (s == 4) v = (int32_t)v;
		else if (s == 2) v = (int16_t)v;
		else if (s == 1) v = (int8_t)v;
		cg_printf(c, "\tmov%c $%lld, %s(%%rip)\n", x86_mem_suf[s], (long long)v, g->sym);
		return;
	}
	if (p < 0) {
		p = x86_grab(f);
		x86_load_reg(f, (uint8_t)p, i->src1);
	}
	x86_clobber(f, (uint8_t)p);
	cg_printf(c, "\tmov%c %s, %s(%%rip)\n", x86_mem_suf[s], reg_name(p, s), g->sym);
}

uint32_t x86_str_global_scratch (X86Fn *f, IRInstr *i, const int8_t *h)
{
	if (f->regs[i->src1].cstate != VR_CONST)
		return h[SC_SRC1] == VR_SPILL || f->regs[i->src1].cstate == VR_GLOBAL;
	int64_t v = x86_const_ext(f, i->src1);
	return types[f->cg->ir->globals[i->target].type].size == 8 && v != (int32_t)v;
}
