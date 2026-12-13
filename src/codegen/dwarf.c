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
	int64_t *cvals;
	uint32_t *block_of;
} CGDwFn;

typedef struct DwarfCtx {
	CGDwFn *fns;
	uint8_t *type_done;
	uint32_t lo;
	uint32_t next_rt;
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
	DW_A_LOCAL_FIXED, DW_A_PARAM_FIXED, DW_A_LEX, DW_A_LOCAL_CONST,
	DW_A_PARAM_CONST, DW_A_RETSTRUCT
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

static const uint8_t dw_ab_cu[] = { 3,8, 0x10,6, 0x11,1, 0x12,1, 0x25,8, 0x1b,8, 0x13,0x0b };
static const uint8_t dw_ab_fn[] = { 3,8, 0x11,1, 0x12,1, 0x40,0x18, 0x49,0x13 };
static const uint8_t dw_ab_base[] = { 3,8, 0x0b,0x0b, 0x3e,0x0b };
static const uint8_t dw_ab_ref[] = { 0x49,0x13 };
static const uint8_t dw_ab_ub[] = { 0x2f,7 };
static const uint8_t dw_ab_st[] = { 3,8, 0x0b,6 };
static const uint8_t dw_ab_mem[] = { 3,8, 0x49,0x13, 0x38,6 };
static const uint8_t dw_ab_bitmem[] = { 3,8, 0x49,0x13, 0x38,6, 0x0d,0x0b, 0x0c,0x0b };
static const uint8_t dw_ab_loc[] = { 3,8, 0x49,0x13, 2,0x17, 0x3a,0x0b, 0x3b,6 };
static const uint8_t dw_ab_glob[] = { 3,8, 0x49,0x13, 2,0x18, 0x3a,0x0b, 0x3b,6 };
static const uint8_t dw_ab_param[] = { 3,8, 0x49,0x13, 2,0x17 };
static const uint8_t dw_ab_inl[] = { 0x31,0x13, 0x11,1, 0x12,1, 0x58,0x0b, 0x59,6 };
static const uint8_t dw_ab_en[] = { 3,8, 0x1c,7 };
static const uint8_t dw_ab_enc_st[] = { 3,8, 0x3e,0x0b, 0x0b,0x06 };
static const uint8_t dw_ab_formal[] = { 3,8, 0x49,0x13 };
static const uint8_t dw_ab_lex[] = { 0x11,1, 0x12,1 };
static const uint8_t dw_ab_lconst[] = { 3,8, 0x49,0x13, 0x1c,7, 0x3a,0x0b, 0x3b,6 };
static const uint8_t dw_ab_pconst[] = { 3,8, 0x49,0x13, 0x1c,7 };
static const uint8_t dw_ab_retst[] = { 0x0b,6 };

static void dw_make_abbrevs (CodeGen *c)
{

	cg_printf(c, "\t.section .debug_abbrev,\"\",@progbits\n.Ldw_abbrev:\n");
	dw_abbrev(c, DW_A_CU, 0x11, 1, dw_ab_cu, sizeof(dw_ab_cu)/2);
	dw_abbrev(c, DW_A_FN, 0x2e, 1, dw_ab_fn, sizeof(dw_ab_fn)/2);
	dw_abbrev(c, DW_A_BASE, 0x24, 0, dw_ab_base, sizeof(dw_ab_base)/2);
	dw_abbrev(c, DW_A_PTR, 0x0f, 0, dw_ab_ref, 1);
	dw_abbrev(c, DW_A_ARRAY, 0x01, 1, dw_ab_ref, 1);
	dw_abbrev(c, DW_A_SUBRANGE, 0x21, 0, dw_ab_ub, 1);
	dw_abbrev(c, DW_A_STRUCT, 0x13, 1, dw_ab_st, 2);
	dw_abbrev(c, DW_A_MEMBER, 0x0d, 0, dw_ab_mem, 3);
	dw_abbrev(c, DW_A_BITMEMBER, 0x0d, 0, dw_ab_bitmem, 5);
	dw_abbrev(c, DW_A_ENUM, 0x04, 1, dw_ab_enc_st, 3);
	dw_abbrev(c, DW_A_ENUMERATOR, 0x28, 0, dw_ab_en, 2);
	dw_abbrev(c, DW_A_TYPEDEF, 0x16, 0, dw_ab_ref, 1);
	dw_abbrev(c, DW_A_LOCAL, 0x34, 0, dw_ab_loc, 5);
	dw_abbrev(c, DW_A_GLOBAL, 0x34, 0, dw_ab_glob, 5);
	dw_abbrev(c, DW_A_PARAM, 0x05, 0, dw_ab_param, 3);
	dw_abbrev(c, DW_A_SUBROUTINE, 0x15, 1, dw_ab_ref, 1);
	dw_abbrev(c, DW_A_INLINED, 0x1d, 0, dw_ab_inl, 5);
	dw_abbrev(c, DW_A_UNION, 0x17, 1, dw_ab_st, 2);
	dw_abbrev(c, DW_A_CLASS, 0x02, 1, dw_ab_st, 2);
	dw_abbrev(c, DW_A_ENUMV, 0x28, 0, dw_ab_en, 2);
	dw_abbrev(c, DW_A_FORMAL, 0x05, 0, dw_ab_formal, 2);
	dw_abbrev(c, DW_A_LOCAL_FIXED, 0x34, 0, dw_ab_glob, 5);
	dw_abbrev(c, DW_A_PARAM_FIXED, 0x05, 0, dw_ab_glob, 5);
	dw_abbrev(c, DW_A_LEX, 0x0b, 1, dw_ab_lex, 2);
	dw_abbrev(c, DW_A_LOCAL_CONST, 0x34, 0, dw_ab_lconst, 5);
	dw_abbrev(c, DW_A_PARAM_CONST, 0x05, 0, dw_ab_pconst, 3);
	dw_abbrev(c, DW_A_RETSTRUCT, 0x13, 1, dw_ab_retst, 1);
	cg_printf(c, "\t.byte %u\n", 0);
}
static void dw_base_type (CodeGen *c, Type *ty)
{
	dw_uleb(c, DW_A_BASE);
	dw_string_n(c, ty->name ? ty->name : "", ty->name ? ty->len : 0);
	cg_printf(c, "\t.byte %u\n", (unsigned)ty->size);
	cg_printf(c, "\t.byte %u\n", (unsigned)(ty->kind == TK_FLOAT ? 0x04 : ty->sign ? 0x05 : 0x07));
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

static TypeId dw_slot_type (TypeId t)
{
	if (type_kind(t) == TK_ARRAY && type_dyn_rank(t) == 0)
		return type_ptr_to(type_flat_element(t));
	return t;
}

static uint32_t dw_ret_size (const TypeId *rets, uint16_t count)
{
	uint32_t off = 0;

	for (uint16_t i = 0; i < count; i++) {
		TypeId st = dw_slot_type(rets[i]);
		uint32_t size = st < type_count ? types[st].size : 0;

		off += (size + 7u) & ~7u;
	}
	return off;
}

static void dw_ret_struct (CodeGen *c, const TypeId *rets, uint16_t count, unsigned id)
{
	uint32_t off = 0;

	cg_printf(c, ".Ldw_rt%u:\n", id);
	dw_uleb(c, DW_A_RETSTRUCT);
	cg_printf(c, "\t.long %u\n", dw_ret_size(rets, count));
	for (uint16_t i = 0; i < count; i++) {
		TypeId st = dw_slot_type(rets[i]);
		char name[16];
		int n = snprintf(name, sizeof(name), "ret%u", (unsigned)i);

		dw_uleb(c, DW_A_MEMBER);
		dw_string_n(c, name, (uint16_t)n);
		dw_type_ref(c, st);
		cg_printf(c, "\t.long %u\n", off);
		if (st < type_count) off += (types[st].size + 7u) & ~7u;
	}
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_fn_type (CodeGen *c, Type *ty)
{
	unsigned id = 0;
	int multi = ty->ret_count > 1;

	if (multi) id = c->dw->next_rt++;
	dw_uleb(c, DW_A_SUBROUTINE);
	if (multi) cg_printf(c, "\t.long .Ldw_rt%u - .Ldw_cu\n", id);
	else dw_type_ref(c, ty->ret_count ? ty->rets[0] : TYPE_VOID);
	for (uint16_t i = 0; i < ty->param_count; i++) {
		dw_uleb(c, DW_A_FORMAL);
		dw_string(c, "");
		dw_type_ref(c, ty->params[i]);
	}
	cg_printf(c, "\t.byte %u\n", 0);
	if (multi) dw_ret_struct(c, ty->rets, ty->ret_count, id);
}

static void dw_slice_member (CodeGen *c, const char *name, TypeId type, uint32_t off)
{
	dw_uleb(c, DW_A_MEMBER);
	dw_string(c, name);
	dw_type_ref(c, type);
	cg_printf(c, "\t.long %u\n", off);
}

static void dw_slice_type (CodeGen *c, Type *ty)
{
	TypeId leaf = type_flat_element(ty->base);
	TypeId ptr = leaf < type_count ? type_ptr_to(leaf) : TYPE_ERROR;
	uint32_t nlen = (uint32_t)type_dyn_rank(ty->base) + 1u;

	dw_uleb(c, DW_A_STRUCT);
	dw_string_n(c, ty->name ? ty->name : "", ty->name ? ty->len : 0);
	cg_printf(c, "\t.long %u\n", (unsigned)ty->size);
	dw_slice_member(c, "data", ptr, 0);
	for (uint32_t k = 0; k < nlen; k++) {
		char name[16];

		if (k == 0) snprintf(name, sizeof(name), "len");
		else snprintf(name, sizeof(name), "len%u", k);
		dw_slice_member(c, name, TYPE_i64, 8u * (k + 1u));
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
		dw_slice_type(c, ty);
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
	if (d->cvals && regs) {
		f->cvals = arena_alloc(c->ir->arena, regs * sizeof(int64_t));
		memcpy(f->cvals, d->cvals, regs * sizeof(int64_t));
	}
	uint32_t count = c->ir->fns[d->fn].count;

	if (d->block_of && count) {
		f->block_of = arena_alloc(c->ir->arena, count * sizeof(uint32_t));
		memcpy(f->block_of, d->block_of, count * sizeof(uint32_t));
	}
}

enum {
	DW_LOC_LIST = 0,
	DW_LOC_CONST,
	DW_LOC_GLOBAL,
	DW_LOC_FIXED
};

static int dw_uniform_home (CodeGen *c, const IRDVar *v, int8_t *home, uint32_t *slot);

static uint8_t dw_cstate (CodeGen *c, uint32_t fn, uint32_t reg)
{
	CGDwFn *f = c->dw->fns + fn;

	if (reg >= c->ir->fns[fn].reg_count || !f->cstate) return VR_NONE;
	return f->cstate[reg];
}

static uint32_t dw_base_reg (CodeGen *c, uint32_t fn, uint32_t reg)
{
	CGDwFn *f = c->dw->fns + fn;

	if (dw_cstate(c, fn, reg) == VR_ALIAS && f->slots) return f->slots[reg];
	return reg;
}

static int dw_scalar (TypeId t)
{
	TypeKind kind = type_kind(t);

	return types[t].size && types[t].size <= 8 && kind != TK_STRUCT
		&& kind != TK_CLASS && kind != TK_ARRAY && kind != TK_SLICE
		&& kind != TK_VOID;
}

static int dw_var_kind (CodeGen *c, const IRDVar *v, int8_t *home, uint32_t *slot)
{
	uint8_t cs = dw_cstate(c, v->fn, v->reg);

	if (cs == VR_CONST && dw_scalar(v->type)) return DW_LOC_CONST;
	if (cs == VR_GLOBAL && dw_scalar(v->type)) return DW_LOC_GLOBAL;
	if (dw_uniform_home(c, v, home, slot)) return DW_LOC_FIXED;
	return DW_LOC_LIST;
}

static int64_t dw_reg_cval (CodeGen *c, const IRDVar *v)
{
	CGDwFn *f = c->dw->fns + v->fn;
	return f->cvals && v->reg < c->ir->fns[v->fn].reg_count ? f->cvals[v->reg] : 0;
}

static void dw_expr (CodeGen *c, int8_t home, uint32_t slot)
{
	if (home >= 0) {
		unsigned reg = (unsigned)c->dwarf_reg((unsigned)home);

		if (reg < 32) {
			cg_printf(c, "\t.byte %u\n", 0x50u + reg);
			return;
		}
		cg_printf(c, "\t.byte %u\n", 0x90u);
		dw_uleb(c, reg);
		return;
	}
	if (home == VR_SPILL) {
		cg_printf(c, "\t.byte %u\n", (unsigned)(0x91));
		dw_sleb(c, c->dwarf_slot(slot));
	}
}

static void dw_loc_term (CodeGen *c)
{
	cg_printf(c, "\t.quad %u\n", 0);
	cg_printf(c, "\t.quad %u\n", 0);
	cg_printf(c, "\t.short %u\n", 0);
}

static int dw_block_loc (CodeGen *c, const IRDVar *v, uint32_t block, int8_t *home, uint32_t *slot)
{
	CGDwFn *f = c->dw->fns + v->fn;
	uint32_t stride = f->block_count;
	uint32_t reg = dw_base_reg(c, v->fn, v->reg);

	if (!stride || block >= stride || reg >= c->ir->fns[v->fn].reg_count)
		return 0;
	*home = f->homes[reg * stride + block];
	if (*home == VR_NO_HOME) return 0;
	*slot = f->slots[reg];
	return 1;
}

static void dw_range_label (CodeGen *c, uint32_t fn, uint32_t i)
{
	if (i >= c->ir->fns[fn].count)
		cg_printf(c, ".Ldw_fn%u_end - .Ldw_fn%u\n", fn, c->dw->lo);
	else cg_printf(c, ".Ldw_i%u_%u - .Ldw_fn%u\n", fn, i, c->dw->lo);
}

static void dw_abs_label (CodeGen *c, uint32_t fn, uint32_t i)
{
	if (i >= c->ir->fns[fn].count)
		cg_printf(c, ".Ldw_fn%u_end\n", fn);
	else cg_printf(c, ".Ldw_i%u_%u\n", fn, i);
}

static void dw_loclist (CodeGen *c, const IRDVar *v, uint32_t idx)
{
	CGDwFn *f = c->dw->fns + v->fn;
	IRFn *fn = c->ir->fns + v->fn;
	IRScope *sc = v->scope < c->ir->debug.scope_count
			? c->ir->debug.scopes + v->scope : NULL;
	uint32_t lo = sc ? sc->start : 0;
	uint32_t hi = sc ? sc->end : fn->count;

	if (v->decl > lo) lo = v->decl;
	if (hi > fn->count) hi = fn->count;

	cg_printf(c, ".Ldw_loc%u:\n", idx);
	if (v->reg >= fn->reg_count || !f->block_of || lo >= hi) {
		dw_loc_term(c);
		return;
	}
	uint32_t i = lo;
	while (i < hi) {
		int8_t home;
		uint32_t slot;

		if (!dw_block_loc(c, v, f->block_of[i], &home, &slot)) {
			i++;
			continue;
		}
		uint32_t j = i + 1;
		while (j < hi) {
			int8_t h2;
			uint32_t s2;

			if (!dw_block_loc(c, v, f->block_of[j], &h2, &s2)) break;
			if (h2 != home || s2 != slot) break;
			j++;
		}
		cg_printf(c, "\t.quad ");
		dw_range_label(c, v->fn, i);
		cg_printf(c, "\t.quad ");
		dw_range_label(c, v->fn, j);
		cg_printf(c, "\t.short .Ldw_le%u_%u_e - .Ldw_le%u_%u_s\n", idx, i, idx, i);
		cg_printf(c, ".Ldw_le%u_%u_s:\n", idx, i);
		dw_expr(c, home, slot);
		cg_printf(c, ".Ldw_le%u_%u_e:\n", idx, i);
		i = j;
	}
	dw_loc_term(c);
}

static void dw_make_loclists (CodeGen *c)
{
	IRDebug *db = &c->ir->debug;

	cg_printf(c, "\t.section .debug_loc,\"\",@progbits\n.Ldw_loc:\n");
	for (uint32_t i = 0; i < db->var_count; i++) {
		IRDVar *v = db->vars + i;
		int8_t home;
		uint32_t slot;

		if (v->kind == DW_VAR_GLOBAL || v->fn >= c->ir->fn_count) continue;
		if (dw_var_kind(c, v, &home, &slot) == DW_LOC_LIST)
			dw_loclist(c, v, i);
	}
}

static int dw_uniform_home (CodeGen *c, const IRDVar *v, int8_t *home, uint32_t *slot)
{
	CGDwFn *f = c->dw->fns + v->fn;
	uint32_t stride = f->block_count;
	uint32_t reg = dw_base_reg(c, v->fn, v->reg);

	if (!stride || reg >= c->ir->fns[v->fn].reg_count || !f->homes) return 0;
	*home = f->homes[reg * stride];
	if (*home == VR_NO_HOME) return 0;
	*slot = f->slots ? f->slots[reg] : 0;
	for (uint32_t b = 1; b < stride; b++)
		if (f->homes[reg * stride + b] != *home) return 0;
	return 1;
}

static void dw_fixed_expr (CodeGen *c, int8_t home, uint32_t slot, uint32_t idx)
{
	cg_printf(c, "\t.byte .Ldw_xe%u_e - .Ldw_xe%u_s\n", idx, idx);
	cg_printf(c, ".Ldw_xe%u_s:\n", idx);
	dw_expr(c, home, slot);
	cg_printf(c, ".Ldw_xe%u_e:\n", idx);
}

static void dw_global_expr (CodeGen *c, uint32_t global, uint32_t size, uint32_t idx)
{
	cg_printf(c, "\t.byte .Ldw_xe%u_e - .Ldw_xe%u_s\n", idx, idx);
	cg_printf(c, ".Ldw_xe%u_s:\n", idx);
	cg_printf(c, "\t.byte %u\n", 0x03);
	cg_printf(c, "\t.quad %s\n", c->ir->globals[global].sym);
	cg_printf(c, "\t.byte %u\n\t.byte %u\n", 0x94, (unsigned)size);
	cg_printf(c, "\t.byte %u\n", 0x9f);
	cg_printf(c, ".Ldw_xe%u_e:\n", idx);
}

static void dw_param_die (CodeGen *c, const IRDVar *v, uint32_t idx)
{
	int8_t home;
	uint32_t slot;
	int kind = dw_var_kind(c, v, &home, &slot);

	if (kind == DW_LOC_CONST) {
		dw_uleb(c, DW_A_PARAM_CONST);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		cg_printf(c, "\t.quad %lld\n",
				(long long)norm_val((uint64_t)dw_reg_cval(c, v), v->type));
		return;
	}
	if (kind == DW_LOC_GLOBAL) {
		dw_uleb(c, DW_A_PARAM_FIXED);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		dw_global_expr(c, (uint32_t)dw_reg_cval(c, v), types[v->type].size, idx);
		cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
		return;
	}
	if (kind == DW_LOC_FIXED) {
		dw_uleb(c, DW_A_PARAM_FIXED);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		dw_fixed_expr(c, home, slot, idx);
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
	uint32_t slot;
	int kind = dw_var_kind(c, v, &home, &slot);

	if (kind == DW_LOC_CONST) {
		dw_uleb(c, DW_A_LOCAL_CONST);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		cg_printf(c, "\t.quad %lld\n",
				(long long)norm_val((uint64_t)dw_reg_cval(c, v), v->type));
		cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
		return;
	}
	if (kind == DW_LOC_GLOBAL) {
		dw_uleb(c, DW_A_LOCAL_FIXED);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		dw_global_expr(c, (uint32_t)dw_reg_cval(c, v), types[v->type].size, idx);
		cg_printf(c, "\t.byte %u\n\t.long %u\n", v->file + 1, (unsigned)v->line);
		return;
	}
	if (kind == DW_LOC_FIXED) {
		dw_uleb(c, DW_A_LOCAL_FIXED);
		dw_string_n(c, v->name, v->len);
		dw_type_ref(c, v->type);
		dw_fixed_expr(c, home, slot, idx);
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

static int dw_scope_used (CodeGen *c, uint32_t scope)
{
	IRDebug *db = &c->ir->debug;

	for (uint32_t i = 0; i < db->var_count; i++)
		if (db->vars[i].kind != DW_VAR_GLOBAL && db->vars[i].scope == scope)
			return 1;
	for (uint32_t i = 0; i < db->scope_count; i++)
		if (db->scopes[i].parent == scope && i != scope && dw_scope_used(c, i))
			return 1;
	return 0;
}

static void dw_scope_die (CodeGen *c, uint32_t scope)
{
	IRDebug *db = &c->ir->debug;
	IRScope *sc = db->scopes + scope;

	dw_uleb(c, DW_A_LEX);
	cg_printf(c, "\t.quad ");
	dw_abs_label(c, sc->fn, sc->start);
	cg_printf(c, "\t.quad ");
	dw_abs_label(c, sc->fn, sc->end);
	for (uint32_t i = 0; i < db->var_count; i++) {
		IRDVar *v = db->vars + i;

		if (v->scope != scope || v->kind == DW_VAR_GLOBAL) continue;
		if (v->kind == DW_VAR_PARAM) dw_param_die(c, v, i);
		else dw_local_die(c, v, i);
	}
	for (uint32_t i = 0; i < db->scope_count; i++)
		if (db->scopes[i].parent == scope && i != scope && dw_scope_used(c, i))
			dw_scope_die(c, i);
	cg_printf(c, "\t.byte %u\n", 0);
}

static void dw_fn_children (CodeGen *c, uint32_t fn)
{
	IRDebug *db = &c->ir->debug;
	uint32_t root = NO_REG;

	for (uint32_t i = 0; i < db->scope_count; i++)
		if (db->scopes[i].fn == fn && db->scopes[i].parent == NO_REG)
			root = i;
	for (uint32_t i = 0; i < db->var_count; i++) {
		IRDVar *v = db->vars + i;

		if (v->fn != fn || v->kind == DW_VAR_GLOBAL) continue;
		if (v->kind == DW_VAR_PARAM) { dw_param_die(c, v, i); continue; }
		if (v->scope == root || v->scope >= db->scope_count)
			dw_local_die(c, v, i);
	}
	for (uint32_t i = 0; i < db->scope_count; i++)
		if (db->scopes[i].parent == root && i != root
				&& dw_scope_used(c, i)) dw_scope_die(c, i);
	for (uint32_t i = 0; i < db->inline_count; i++)
		if (db->inlines[i].caller == fn) dw_inlined_die(c, i);
	cg_printf(c, "\t.byte %u\n", 0);
}

static IRDRet *dw_fn_ret (CodeGen *c, uint32_t fn)
{
	for (uint32_t i = 0; i < c->ir->debug.ret_count; i++)
		if (c->ir->debug.rets[i].fn == fn) return c->ir->debug.rets + i;
	return NULL;
}

static void dw_fn_die (CodeGen *c, uint32_t fn)
{
	IRFn *f = c->ir->fns + fn;
	IRDRet *r = dw_fn_ret(c, fn);
	unsigned id = 0;

	if (r) {
		id = c->dw->next_rt++;
		dw_ret_struct(c, r->types, r->count, id);
	}
	cg_printf(c, ".Ldw_f%u:\n", fn);
	dw_uleb(c, DW_A_FN);
	dw_string_n(c, f->name ? f->name : "", f->len);
	cg_printf(c, "\t.quad .Ldw_fn%u\n\t.quad .Ldw_fn%u_end\n", fn, fn);
	cg_printf(c, "\t.byte %u\n", (unsigned)(1));
	cg_printf(c, "\t.byte %u\n", (unsigned)(0x9c));
	if (r) cg_printf(c, "\t.long .Ldw_rt%u - .Ldw_cu\n", id);
	else dw_type_ref(c, f->ret_type);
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

	for (uint32_t i = 0; i < ir->debug.ret_count; i++) {
		IRDRet *r = ir->debug.rets + i;

		for (uint16_t j = 0; j < r->count; j++)
			dw_slot_type(r->types[j]);
	}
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
	c->dw->type_done = calloc(TYPE_MAX, 1);
	c->dw->lo = NO_REG;
	for (uint32_t f = 0; f < c->ir->fn_count; f++)
		if (c->dw->lo == NO_REG && c->dw->fns[f].block_count) c->dw->lo = f;
	dw_make_abbrevs(c);
	dw_make_loclists(c);
	dw_make_info(c);
	free(c->dw->type_done);
	c->dw->type_done = NULL;
}
