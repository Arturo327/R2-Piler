#include <stdio.h>
#include "destroy/destroy.h"
#include "destroy/effects_internal.h"
#include "ir/internal.h"

#include <string.h>

enum {
	FAM_NONE = 0,
	FAM_ALLOC,
	FAM_ALLOC_FCLOSE,
	FAM_FREE,
	FAM_REALLOC,
	FAM_GETLINE,
	FAM_ASPRINTF
};


static int fam_mangled_match (const char *name, uint16_t len, const char *fam, uint32_t plen)
{
	for (uint32_t p = 1; p + plen <= len; p++) {
		uint32_t num = 0;
		if (memcmp(name + p, fam, plen)) continue;
		if (name[p - 1] < '0' || name[p - 1] > '9') continue;
		uint32_t q = p;
		while (q > 0 && name[q - 1] >= '0' && name[q - 1] <= '9') q--;
		if (q == 0 || name[q - 1] != '_') continue;
		for (uint32_t i = q; i < p; i++)
			num = num * 10 + (uint32_t)(name[i] - '0');
		if (num != plen) continue;
		uint32_t after = p + plen;
		if (after == len || name[after] == '_') return 1;
	}
	return 0;
}

static int fam_kind (const char *name, uint16_t len)
{
	static const struct {
		const char *name;
		int kind;
	} tab[] = {
		{ "malloc", FAM_ALLOC }, { "calloc", FAM_ALLOC },
		{ "aligned_alloc", FAM_ALLOC }, { "strdup", FAM_ALLOC },
		{ "strndup", FAM_ALLOC }, { "fopen", FAM_ALLOC_FCLOSE },
		{ "fdopen", FAM_ALLOC_FCLOSE }, { "free", FAM_FREE },
		{ "fclose", FAM_FREE }, { "realloc", FAM_REALLOC },
		{ "reallocarray", FAM_REALLOC },
		{ "getline", FAM_GETLINE }, { "asprintf", FAM_ASPRINTF }
	};

	for (uint32_t i = 0; i < sizeof(tab) / sizeof(tab[0]); i++) {
		uint32_t plen = (uint32_t)strlen(tab[i].name);

		if (len == plen && !memcmp(name, tab[i].name, plen))
			return tab[i].kind;
		if (fam_mangled_match(name, len, tab[i].name, plen))
			return tab[i].kind;
	}
	return FAM_NONE;
}

static int fam_ret_ptr (IRFn *fn)
{
	return type_kind(type_repr(fn->ret_type)) == TK_PTR;
}

static void fam_setup (Destroyer *d, IRFn *fn, uint32_t effect0)
{
	IR *ir = d->ir;

	fn->has_effects = 1;
	fn->effect_count = fn->param_count;
	fn->param_effects = arena_alloc(ir->arena,
			fn->effect_count ? fn->effect_count : 1);
	memset(fn->param_effects, IR_EFFECT_NONE,
			fn->effect_count ? fn->effect_count : 1);
	if (fn->effect_count) fn->param_effects[0] = (uint8_t)effect0;
}

static void fam_cell0 (Destroyer *d, IRFn *fn)
{
	IR *ir = d->ir;
	int known;
	TypeId t = fn_first_param(d, fn, &known);

	if (!known || !fn->param_count) return;
	fn->param_cell = arena_alloc(ir->arena, fn->param_count);
	fn->param_cell_type = arena_alloc(ir->arena, sizeof(TypeId) * fn->param_count);
	fn->param_cell_release = arena_alloc(ir->arena, sizeof(char *) * fn->param_count);
	memset(fn->param_cell, 0, fn->param_count);
	memset(fn->param_cell_type, 0, sizeof(TypeId) * fn->param_count);
	memset(fn->param_cell_release, 0, sizeof(char *) * fn->param_count);
	fn->param_cell[0] = 2;
	fn->param_cell_type[0] = type_kind(type_repr(t)) == TK_PTR ? types[t].base : TYPE_i64;
}

static void apply_family_effect (Destroyer *d, IRFn *fn, int kind)
{
	if (kind == FAM_ALLOC && fam_ret_ptr(fn)) {
		fam_setup(d, fn, IR_EFFECT_NONE);
		fn->ret_effect = IR_RET_RELEASE;
		ensure_ret_annot(d->ir, fn, 1);
		fn->ret_annot[0] = 1;
	} else if (kind == FAM_ALLOC_FCLOSE && fam_ret_ptr(fn)) {
		fam_setup(d, fn, IR_EFFECT_NONE);
		fn->ret_effect = IR_RET_RELEASE;
		fn->ret_release = resolve_iface_sym(d, "fclose", 6, fn_line(d, fn));
		ensure_ret_annot(d->ir, fn, 1);
		fn->ret_annot[0] = 1;
	} else if (kind == FAM_FREE && fn->param_count == 1
			&& fn_param_ptr_like(d, fn)) {
		fam_setup(d, fn, IR_EFFECT_RELEASED);
	} else if (kind == FAM_REALLOC && fam_ret_ptr(fn) && fn->param_count == 2) {
		fam_setup(d, fn, IR_EFFECT_RELEASED);
		fn->ret_effect = IR_RET_RELEASE;
		ensure_ret_annot(d->ir, fn, 1);
		fn->ret_annot[0] = 1;
	} else if (kind == FAM_GETLINE && fn->param_count == 3) {
		fam_setup(d, fn, IR_EFFECT_NONE);
		fam_cell0(d, fn);
	} else if (kind == FAM_ASPRINTF && fn->param_count >= 2) {
		fam_setup(d, fn, IR_EFFECT_NONE);
		fam_cell0(d, fn);
	}
}

void apply_family_effects (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;
		int kind;

		if (fn->has_effects || !fn->is_extern) continue;
		kind = fam_kind(fn->name, fn->len);
		if (kind != FAM_NONE) apply_family_effect(d, fn, kind);
	}
}

