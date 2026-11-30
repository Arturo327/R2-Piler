#include "codegen/dwarf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct CGDwFn {
	uint32_t block_count;
	uint32_t frame;
	int8_t *homes;
	uint32_t *slots;
	uint8_t *labeled;
	uint8_t *cstate;
} CGDwFn;

typedef struct DwarfCtx {
	CGDwFn *fns;
	uint8_t *type_done;
	uint32_t lo;
} DwarfCtx;

void dwarf_init (CodeGen *c)
{
	if (!c->dwarf) return;
	c->dw = calloc(1, sizeof(DwarfCtx));
	if (!c->dw) {
		fprintf(stderr, "Not enough memory\n");
		exit(1);
	}
	c->dw->fns = calloc((size_t)c->ir->fn_count + 1, sizeof(CGDwFn));
	if (!c->dw->fns) {
		fprintf(stderr, "Not enough memory\n");
		exit(1);
	}
}

void dwarf_release (CodeGen *c)
{
	if (!c->dw) return;
	free(c->dw->fns);
	free(c->dw);
	c->dw = NULL;
}

void dwarf_make_file (CodeGen *c, const char *path)
{
	if (!c->dwarf) return;
	cg_printf(c, "\t.file 1 \"%s\"\n", path);
	for (uint32_t i = 1; i < c->ir->debug.file_count; i++)
		cg_printf(c, "\t.file %u \"%s\"\n", i + 1,
				c->ir->debug.files[i]);
	cg_printf(c, "\t.text\n");
}

void dwarf_make_loc (CodeGen *c, uint16_t line)
{
	if (!c->dwarf || !line || line == c->dwarf_line) return;
	cg_printf(c, "\t.loc 1 %u\n", (unsigned)line);
	c->dwarf_line = line;
}


static void dw_uleb (CodeGen *c, uint32_t v)
{
	do {
		unsigned b = v & 0x7Fu;

		v >>= 7;
		cg_printf(c, "\t.byte %u\n", b | (v ? 0x80u : 0));
	} while (v);
}

static void dw_sleb (CodeGen *c, int32_t v)
{
	int more = 1;

	while (more) {
		unsigned b = (unsigned)v & 0x7Fu;

		v >>= 7;
		more = !((v == 0 && !(b & 0x40)) || (v == -1 && (b & 0x40)));
		cg_printf(c, "\t.byte %u\n", (unsigned)(b | (more ? 0x80u : 0)));
	}
}

static void dw_string_n (CodeGen *c, const char *s, uint16_t len)
{
	cg_printf(c, "\t.string \"");
	for (uint16_t i = 0; i < len; i++, s++) {
		unsigned ch = (unsigned char)*s;

		if (ch == '"' || ch == '\\') cg_printf(c, "\\%c", *s);
		else if (ch < 0x20 || ch >= 0x7f) cg_printf(c, "\\%03o", ch);
		else cg_printf(c, "%c", *s);
	}
	cg_printf(c, "\"\n");
}

static void dw_string (CodeGen *c, const char *s)
{
	cg_printf(c, "\t.string \"");
	for (; *s; s++) {
		unsigned ch = (unsigned char)*s;

		if (ch == '"' || ch == '\\') cg_printf(c, "\\%c", *s);
		else if (ch < 0x20 || ch >= 0x7f) cg_printf(c, "\\%03o", ch);
		else cg_printf(c, "%c", *s);
	}
	cg_printf(c, "\"\n");
}

static void dw_type_ref (CodeGen *c, TypeId t)
{
	if (t >= type_count) {
		cg_printf(c, "\t.long %u\n", 0);
		return;
	}
	cg_printf(c, "\t.long .Ldw_t%u - .Ldw_cu\n", (unsigned)t);
}

enum {
	DW_A_CU = 1, DW_A_FN, DW_A_BASE, DW_A_PTR, DW_A_ARRAY, DW_A_SUBRANGE,
	DW_A_STRUCT, DW_A_MEMBER, DW_A_BITMEMBER, DW_A_ENUM, DW_A_ENUMERATOR,
	DW_A_TYPEDEF, DW_A_LOCAL, DW_A_GLOBAL, DW_A_PARAM, DW_A_SUBROUTINE,
	DW_A_INLINED, DW_A_UNION, DW_A_CLASS, DW_A_ENUMV, DW_A_FORMAL,
	DW_A_LOCAL_FIXED, DW_A_PARAM_FIXED
};

static void dw_abbrev (CodeGen *c, unsigned code, unsigned tag, unsigned kids,
		const uint8_t *attrs, unsigned n)
{
	dw_uleb(c, code);
	dw_uleb(c, tag);
	cg_printf(c, "\t.byte %u\n", (unsigned)(kids));
	for (unsigned i = 0; i < n; i++) {
		dw_uleb(c, attrs[i * 2]);
		dw_uleb(c, attrs[i * 2 + 1]);
	}
	cg_printf(c, "\t.byte %u\n", 0);
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_make_abbrevs (CodeGen *c)
{
	static const uint8_t cu[] = { 3,8, 0x10,6, 0x11,1, 0x12,1, 0x25,8, 0x1b,8, 0x13,0x0b };
	static const uint8_t fn[] = { 3,8, 0x11,1, 0x12,1, 0x40,0x18, 0x49,0x13 };
	static const uint8_t base[] = { 3,8, 0x0b,0x0b, 0x3e,0x0b };
	static const uint8_t ref[] = { 0x49,0x13 };
	static const uint8_t ub[] = { 0x2f,7 };
	static const uint8_t st[] = { 3,8, 0x0b,6 };
	static const uint8_t mem[] = { 3,8, 0x49,0x13, 0x38,6 };
	static const uint8_t bitmem[] = { 3,8, 0x49,0x13, 0x38,6, 0x0d,0x0b, 0x0c,0x0b };
	static const uint8_t loc[] = { 3,8, 0x49,0x13, 2,0x17, 0x3a,0x0b, 0x3b,6 };
	static const uint8_t glob[] = { 3,8, 0x49,0x13, 2,0x18, 0x3a,0x0b, 0x3b,6 };
	static const uint8_t param[] = { 3,8, 0x49,0x13, 2,0x17 };
	static const uint8_t inl[] = { 0x31,0x13, 0x11,1, 0x12,1, 0x58,0x0b, 0x59,6 };
	static const uint8_t en[] = { 3,8, 0x1c,7 };
	static const uint8_t enc_st[] = { 3,8, 0x3e,0x0b, 0x0b,0x06 };
	static const uint8_t formal[] = { 3,8, 0x49,0x13 };

	cg_printf(c, "\t.section .debug_abbrev,\"\",@progbits\n.Ldw_abbrev:\n");
	dw_abbrev(c, DW_A_CU, 0x11, 1, cu, sizeof(cu)/2);
	dw_abbrev(c, DW_A_FN, 0x2e, 1, fn, sizeof(fn)/2);
	dw_abbrev(c, DW_A_BASE, 0x24, 0, base, sizeof(base)/2);
	dw_abbrev(c, DW_A_PTR, 0x0f, 0, ref, 1);
	dw_abbrev(c, DW_A_ARRAY, 0x01, 1, ref, 1);
	dw_abbrev(c, DW_A_SUBRANGE, 0x21, 0, ub, 1);
	dw_abbrev(c, DW_A_STRUCT, 0x13, 1, st, 2);
	dw_abbrev(c, DW_A_MEMBER, 0x0d, 0, mem, 3);
	dw_abbrev(c, DW_A_BITMEMBER, 0x0d, 0, bitmem, 5);
	dw_abbrev(c, DW_A_ENUM, 0x04, 1, enc_st, 3);
	dw_abbrev(c, DW_A_ENUMERATOR, 0x28, 0, en, 2);
	dw_abbrev(c, DW_A_TYPEDEF, 0x16, 0, ref, 1);
	dw_abbrev(c, DW_A_LOCAL, 0x34, 0, loc, 5);
	dw_abbrev(c, DW_A_GLOBAL, 0x34, 0, glob, 5);
	dw_abbrev(c, DW_A_PARAM, 0x05, 0, param, 3);
	dw_abbrev(c, DW_A_SUBROUTINE, 0x15, 1, ref, 1);
	dw_abbrev(c, DW_A_INLINED, 0x1d, 0, inl, 5);
	dw_abbrev(c, DW_A_UNION, 0x17, 1, st, 2);
	dw_abbrev(c, DW_A_CLASS, 0x02, 1, st, 2);
	dw_abbrev(c, DW_A_ENUMV, 0x28, 0, en, 2);
	dw_abbrev(c, DW_A_FORMAL, 0x05, 0, formal, 2);
	dw_abbrev(c, DW_A_LOCAL_FIXED, 0x34, 0, glob, 5);
	dw_abbrev(c, DW_A_PARAM_FIXED, 0x05, 0, glob, 5);
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_base_type (CodeGen *c, Type *ty)
{
	dw_uleb(c, DW_A_BASE);
	dw_string_n(c, ty->name ? ty->name : "", ty->name ? ty->len : 0);
	cg_printf(c, "\t.byte %u\n", (unsigned)ty->size);
	cg_printf(c, "\t.byte %u\n", (unsigned)(ty->sign ? 0x05 : 0x07));
}

static void dw_member (CodeGen *c, StructField *f)
{
	dw_uleb(c, f->bits ? DW_A_BITMEMBER : DW_A_MEMBER);
	dw_string_n(c, f->name ? f->name : "", f->name ? f->len : 0);
	dw_type_ref(c, f->type);
	cg_printf(c, "\t.long %u\n", (unsigned)(f->offset));
	if (f->bits) {
		cg_printf(c, "\t.byte %u\n", (unsigned)(f->bits));
		cg_printf(c, "\t.byte %u\n", (unsigned)(f->bit_off));
	}
}

static void dw_struct_type (CodeGen *c, Type *ty, unsigned tag)
{
	dw_uleb(c, tag);
	dw_string_n(c, ty->name ? ty->name : "", ty->name ? ty->len : 0);
	cg_printf(c, "\t.long %u\n", (unsigned)(ty->size));
	for (uint16_t i = 0; i < ty->field_count; i++)
		dw_member(c, ty->fields + i);
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_enum_type (CodeGen *c, Type *ty)
{
	dw_uleb(c, DW_A_ENUM);
	dw_string_n(c, ty->name ? ty->name : "", ty->name ? ty->len : 0);
	cg_printf(c, "\t.byte %u\n", (unsigned)(ty->sign ? 0x05 : 0x07));
	cg_printf(c, "\t.long %u\n", (unsigned)(ty->size));
	for (uint16_t i = 0; i < ty->variant_count; i++) {
		dw_uleb(c, DW_A_ENUMV);
		dw_string_n(c, ty->variants[i].name ? ty->variants[i].name : "",
				ty->variants[i].name ? ty->variants[i].len : 0);
		cg_printf(c, "\t.quad %u\n", (unsigned)ty->variants[i].value);
	}
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_fn_type (CodeGen *c, Type *ty)
{
	dw_uleb(c, DW_A_SUBROUTINE);
	dw_type_ref(c, ty->ret_count ? ty->rets[0] : TYPE_VOID);
	for (uint16_t i = 0; i < ty->param_count; i++) {
		dw_uleb(c, DW_A_FORMAL);
		dw_string(c, "");
		dw_type_ref(c, ty->params[i]);
	}
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_ensure_type (CodeGen *c, TypeId t)
{
	if (t >= type_count || c->dw->type_done[t]) return;
	c->dw->type_done[t] = 1;
	cg_printf(c, ".Ldw_t%u:\n", (unsigned)t);
	Type *ty = types + t;

	switch (ty->kind)
	{
	case TK_PTR:
		dw_uleb(c, DW_A_PTR); dw_type_ref(c, ty->base);
		return;
	case TK_ALIAS: case TK_NEWTYPE:
		dw_uleb(c, DW_A_TYPEDEF);
		dw_string_n(c, ty->name ? ty->name : "", ty->name ? ty->len : 0);
		dw_type_ref(c, ty->base);
		return;
	case TK_ENUM:
		if (ty->base < type_count) ty->sign = types[ty->base].sign;
		dw_enum_type(c, ty);
		return;
	case TK_STRUCT: case TK_CLASS:
		dw_struct_type(c, ty, ty->is_union ? DW_A_UNION
				: ty->kind == TK_CLASS ? DW_A_CLASS : DW_A_STRUCT);
		return;
	case TK_ARRAY:
		dw_uleb(c, DW_A_ARRAY); dw_type_ref(c, ty->base);
		dw_uleb(c, DW_A_SUBRANGE);
		cg_printf(c, "\t.quad %u\n", (unsigned)(ty->count ? (unsigned)ty->count - 1 : 0));
		cg_printf(c, "\t.byte %u\n", 0);
		return;
	case TK_FN: dw_fn_type(c, ty);
		return;
	case TK_SLICE:
		dw_struct_type(c, ty, DW_A_STRUCT);
		return;
	default: dw_base_type(c, ty);
		return;
	}
}

void dwarf_capture (CodeGen *c, const DwFnData *d)
{
	CGDwFn *f = c->dw->fns + d->fn;
	uint32_t regs = c->ir->fns[d->fn].reg_count;

	f->block_count = d->block_count;
	f->frame = d->frame;
	if (d->homes && regs && d->block_count) {
		size_t n = (size_t)regs * d->block_count;

		f->homes = arena_alloc(c->ir->arena, n);
		memcpy(f->homes, d->homes, n);
	}
	if (d->slots && regs) {
		f->slots = arena_alloc(c->ir->arena, regs * sizeof(uint32_t));
		memcpy(f->slots, d->slots, regs * sizeof(uint32_t));
	}
	if (d->labeled && d->block_count) {
		f->labeled = arena_alloc(c->ir->arena, d->block_count);
		memcpy(f->labeled, d->labeled, d->block_count);
	}
	if (d->cstate && regs) {
		f->cstate = arena_alloc(c->ir->arena, regs);
		memcpy(f->cstate, d->cstate, regs);
	}
}

static int dw_is_const (CodeGen *c, uint32_t fn, uint32_t reg)
{
	CGDwFn *f = c->dw->fns + fn;

	return reg < c->ir->fns[fn].reg_count && f->cstate
		&& (f->cstate[reg] == VR_CONST || f->cstate[reg] == VR_ALIAS
		|| f->cstate[reg] == VR_GLOBAL);
}

static unsigned dw_dwarf_reg (unsigned r)
{
	static const uint8_t map[14] = { 0, 2, 1, 4, 5, 8, 9, 10, 11, 3, 12, 13, 14, 15 };
	unsigned reg = 0;

	if (r < 14) reg = map[r];
	return reg;
}

static void dw_expr (CodeGen *c, int8_t home, uint32_t slot, uint32_t frame)
{
	if (home >= 0) {
		cg_printf(c, "\t.byte %u\n", (unsigned)(0x50u + dw_dwarf_reg((unsigned)home)));
		return;
	}
	if (home == VR_SPILL) {
		cg_printf(c, "\t.byte %u\n", (unsigned)(0x91));
		dw_sleb(c, -(int32_t)slot - 8);
	}
	(void)frame;
}

static void dw_loclist (CodeGen *c, const IRDVar *v, uint32_t idx)
{
	CGDwFn *f = c->dw->fns + v->fn;
	uint32_t regs = c->ir->fns[v->fn].reg_count;
	uint32_t stride = f->block_count;

	cg_printf(c, ".Ldw_loc%u:\n", idx);
	if (v->reg >= regs || !stride) {
		cg_printf(c, "\t.quad %u\n", 0);
		cg_printf(c, "\t.quad %u\n", 0);
		cg_printf(c, "\t.short %u\n", 0);
		return;
	}
	for (uint32_t b = 0; b < stride; b++) {
		uint32_t end = b + 1;

		if (!f->labeled[b]) continue;
		while (end < stride && !f->labeled[end]) end++;
		cg_printf(c, "\t.quad .Ldw_b%u_%u - .Ldw_fn%u\n", v->fn, b, c->dw->lo);
		if (end < stride)
			cg_printf(c, "\t.quad .Ldw_b%u_%u - .Ldw_fn%u\n", v->fn, end, c->dw->lo);
		else cg_printf(c, "\t.quad .Ldw_fn%u_end - .Ldw_fn%u\n", v->fn, c->dw->lo);
		cg_printf(c, "\t.short .Ldw_le%u_%u_e - .Ldw_le%u_%u_s\n", idx, b, idx, b);
		cg_printf(c, ".Ldw_le%u_%u_s:\n", idx, b);
		dw_expr(c, f->homes[v->reg * stride + b], f->slots[v->reg], f->frame);
		cg_printf(c, ".Ldw_le%u_%u_e:\n", idx, b);
	}
	cg_printf(c, "\t.quad %u\n", 0);
	cg_printf(c, "\t.quad %u\n", 0);
	cg_printf(c, "\t.short %u\n", 0);
}

static void dw_make_loclists (CodeGen *c)
{
	IRDebug *db = &c->ir->debug;

	cg_printf(c, "\t.section .debug_loc,\"\",@progbits\n.Ldw_loc:\n");
	for (uint32_t i = 0; i < db->var_count; i++) {
		IRDVar *v = db->vars + i;

		if (v->kind != DW_VAR_GLOBAL && v->fn < c->ir->fn_count)
			dw_loclist(c, v, i);
	}
}

static int dw_uniform_home (CodeGen *c, const IRDVar *v, int8_t *home)
{
	CGDwFn *f = c->dw->fns + v->fn;
	uint32_t stride = f->block_count;

	if (!stride || v->reg >= c->ir->fns[v->fn].reg_count) return 0;
	if (dw_is_const(c, v->fn, v->reg)) return 0;
	*home = f->homes[v->reg * stride];
	for (uint32_t b = 1; b < stride; b++)
		if (f->homes[v->reg * stride + b] != *home) return 0;
	return 1;
}

static void dw_fixed_expr (CodeGen *c, int8_t home, uint32_t slot, uint32_t idx)
{
	cg_printf(c, "\t.byte .Ldw_xe%u_e - .Ldw_xe%u_s\n", idx, idx);
	cg_printf(c, ".Ldw_xe%u_s:\n", idx);
	dw_expr(c, home, slot, 0);
	cg_printf(c, ".Ldw_xe%u_e:\n", idx);
}

static void dw_param_die (CodeGen *c, const IRDVar *v, uint32_t idx)
{
	int8_t home;

	if (dw_uniform_home(c, v, &home)) {
		dw_uleb(c, DW_A_PARAM_FIXED);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		dw_fixed_expr(c, home, c->dw->fns[v->fn].slots[v->reg], idx);
		cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
		return;
	}
	dw_uleb(c, DW_A_PARAM);
	dw_string_n(c, v->name, v->len);
	dw_type_ref(c, v->type);
	cg_printf(c, "\t.long .Ldw_loc%u - .Ldw_loc\n", idx);
}

static void dw_local_die (CodeGen *c, const IRDVar *v, uint32_t idx)
{
	int8_t home;

	if (dw_uniform_home(c, v, &home)) {
		dw_uleb(c, DW_A_LOCAL_FIXED);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		dw_fixed_expr(c, home, c->dw->fns[v->fn].slots[v->reg], idx);
		cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
		return;
	}
	dw_uleb(c, DW_A_LOCAL);
	dw_string_n(c, v->name, v->len);
	dw_type_ref(c, v->type);
	cg_printf(c, "\t.long .Ldw_loc%u - .Ldw_loc\n", idx);
	cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
}

static void dw_inlined_die (CodeGen *c, uint32_t idx)
{
	IRDInline *in = c->ir->debug.inlines + idx;

	dw_uleb(c, DW_A_INLINED);
	cg_printf(c, "\t.long .Ldw_f%u - .Ldw_cu\n", (unsigned)in->callee);
	cg_printf(c, "\t.quad .Ldw_i%u_s\n\t.quad .Ldw_i%u_e\n", idx, idx);
	cg_printf(c, "\t.byte %u\n", (unsigned)(in->file + 1));
	cg_printf(c, "\t.long %u\n", (unsigned)(in->line));
}

static void dw_fn_children (CodeGen *c, uint32_t fn)
{
	IRDebug *db = &c->ir->debug;

	for (uint32_t i = 0; i < db->var_count; i++) {
		IRDVar *v = db->vars + i;

		if (v->fn != fn) continue;
		if (v->kind == DW_VAR_PARAM) dw_param_die(c, v, i);
		else dw_local_die(c, v, i);
	}
	for (uint32_t i = 0; i < db->inline_count; i++)
		if (db->inlines[i].caller == fn) dw_inlined_die(c, i);
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_fn_die (CodeGen *c, uint32_t fn)
{
	IRFn *f = c->ir->fns + fn;

	cg_printf(c, ".Ldw_f%u:\n", fn);
	dw_uleb(c, DW_A_FN);
	dw_string_n(c, f->name ? f->name : "", f->len);
	cg_printf(c, "\t.quad .Ldw_fn%u\n\t.quad .Ldw_fn%u_end\n", fn, fn);
	cg_printf(c, "\t.byte %u\n", (unsigned)(1));
	cg_printf(c, "\t.byte %u\n", (unsigned)(0x9c));
	dw_type_ref(c, f->ret_type);
	dw_fn_children(c, fn);
}

static void dw_global_die (CodeGen *c, uint32_t idx)
{
	IRDVar *v = c->ir->debug.vars + idx;
	IRGlobal *g = c->ir->globals + v->global;

	dw_uleb(c, DW_A_GLOBAL);
	dw_string_n(c, v->name, v->len);
	dw_type_ref(c, v->type);
	cg_printf(c, "\t.byte %u\n", (unsigned)(9));
	cg_printf(c, "\t.byte %u\n", (unsigned)(0x03));
	cg_printf(c, "\t.quad %s\n", g->sym);
	cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
}

static void dw_make_info (CodeGen *c)
{
	IR *ir = c->ir;

	cg_printf(c, "\t.section .debug_info,\"\",@progbits\n.Ldw_cu:\n");
	cg_printf(c, "\t.long .Ldw_cu_end - .Ldw_cu - 4\n");
	cg_printf(c, "\t.short %u\n", (unsigned)(4));
	cg_printf(c, "\t.long %u\n", 0);
	cg_printf(c, "\t.byte %u\n", (unsigned)(8));
	dw_uleb(c, DW_A_CU);
	dw_string(c, ir->source ? ir->source : "");
	cg_printf(c, "\t.long %u\n", 0);
	uint32_t lo = c->dw->lo, hi = c->dw->lo;

	for (uint32_t f = lo; f < ir->fn_count; f++)
		if (c->dw->fns[f].block_count) hi = f;
	if (lo == NO_REG) {
		cg_printf(c, "\t.quad %u\n", 0);
		cg_printf(c, "\t.quad %u\n", 0);
	} else {
		cg_printf(c, "\t.quad .Ldw_fn%u\n\t.quad .Ldw_fn%u_end\n", lo, hi);
	}
	dw_string(c, "r2p");
	dw_string(c, "");
	cg_printf(c, "\t.byte %u\n", (unsigned)(0x0c));

	for (uint32_t t = 0; t < type_count; t++)
		dw_ensure_type(c, (TypeId)t);
	for (uint32_t f = 0; f < ir->fn_count; f++)
		if (c->dw->fns[f].block_count) dw_fn_die(c, f);
	for (uint32_t i = 0; i < ir->debug.var_count; i++)
		if (ir->debug.vars[i].kind == DW_VAR_GLOBAL) dw_global_die(c, i);
	cg_printf(c, "\t.byte %u\n", 0);
	cg_printf(c, ".Ldw_cu_end:\n");
}

void dwarf_make_sections (CodeGen *c)
{
	if (!c->dwarf || !c->ir->fn_count) return;
	c->dw->type_done = calloc(type_count, 1);
	c->dw->lo = NO_REG;
	for (uint32_t f = 0; f < c->ir->fn_count; f++)
		if (c->dw->lo == NO_REG && c->dw->fns[f].block_count) c->dw->lo = f;
	dw_make_abbrevs(c);
	dw_make_loclists(c);
	dw_make_info(c);
	free(c->dw->type_done);
	c->dw->type_done = NULL;
}
