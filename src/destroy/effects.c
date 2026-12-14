#include "destroy/destroy.h"
#include "ir/internal.h"
#include "sema/common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t class_destroy_scan (Destroyer *d, TypeId cls)
{
	AST *ast = d->ir->ast;
	uint32_t decl = types[cls].decl;

	if (decl >= ast->count) return NO_SYMBOL;
	for (uint32_t m = ast->nodes[decl].child; m != NO_NODE; m = ast->nodes[m].next_bro) {
		ASTNode *fn = ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_DESTROY)
				&& fn->sym != NO_SYMBOL)
			return fn->sym;
	}
	return NO_SYMBOL;
}

uint32_t class_destroy_sym (Destroyer *d, TypeId cls)
{
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return NO_SYMBOL;
	if (!d->cls_destroy_cache) {
		d->cls_destroy_cache = arena_alloc(d->root_arena,
				sizeof(uint32_t) * (type_count ? type_count : 1));
		d->cls_destroy_seen = arena_alloc(d->root_arena, type_count ? type_count : 1);
		memset(d->cls_destroy_seen, 0, type_count);
	}
	if (!d->cls_destroy_seen[cls]) {
		d->cls_destroy_seen[cls] = 1;
		d->cls_destroy_cache[cls] = class_destroy_scan(d, cls);
	}
	return d->cls_destroy_cache[cls];
}

static void set_self_effect (Destroyer *d, IRFn *fn, ASTNode *n)
{
	AST *ast = d->ir->ast;

	if (n->child == NO_NODE) return;
	uint32_t first = ast->nodes[n->child].child;
	int has_self = first != NO_NODE && (ast->nodes[first].flags & NODE_FLAG_SELF);

	if (!has_self && !(n->flags & NODE_FLAG_DESTROY)) return;
	uint32_t slot = 0;
	fn->effect_count = 1;
	if (has_self) {
		uint32_t ret = ast->nodes[n->child].next_bro;

		slot = (uint32_t)fn_uses_sret(d->ir, ret);
		if (slot >= fn->param_count) return;
		fn->effect_count = fn->param_count;
	}
	fn->param_effects = arena_alloc(d->ir->arena, fn->effect_count);
	memset(fn->param_effects, IR_EFFECT_ESCAPE, fn->effect_count);
	fn->has_effects = 1;
	if (n->flags & NODE_FLAG_INIT) {
		fn->destroy_sym = class_destroy_sym(d, d->sema->table.symbols[n->sym].owner);
		fn->param_effects[slot] = fn->destroy_sym == NO_SYMBOL
				? IR_EFFECT_NONE : IR_EFFECT_REINIT;
	} else if (n->flags & NODE_FLAG_DESTROY) {
		fn->param_effects[slot] = IR_EFFECT_DROPPED;
	} else {
		fn->param_effects[slot] = IR_EFFECT_NONE;
	}
}

static int type_ptr_like (TypeId t)
{
	switch (type_kind(type_repr(t)))
	{
	case TK_PTR: case TK_SLICE: case TK_ARRAY: return 1;
	default: return 0;
	}
}

static TypeId fn_first_param (Destroyer *d, IRFn *fn, int *known)
{
	IR *ir = d->ir;

	*known = 0;
	if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) return TYPE_VOID;
	uint32_t args = ir->ast->nodes[fn->decl].child;

	if (args == NO_NODE || ir->ast->nodes[args].child == NO_NODE) return TYPE_VOID;
	*known = 1;
	return ir->ast->nodes[ir->ast->nodes[args].child].data_type;
}

static int fn_param_ptr_like (Destroyer *d, IRFn *fn)
{
	int known;
	TypeId t = fn_first_param(d, fn, &known);

	return !known || type_ptr_like(t) || type_is_struct_like(t);
}

static int fn_param_int_like (Destroyer *d, IRFn *fn)
{
	int known;
	TypeId t = fn_first_param(d, fn, &known);
	TypeKind k = known ? type_kind(type_repr(t)) : TK_VOID;

	return !known || (!type_ptr_like(t) && k != TK_CLASS && k != TK_STRUCT);
}

static uint16_t fn_line (Destroyer *d, IRFn *fn)
{
	if (fn->decl == NO_NODE || fn->decl >= d->ir->ast->count) return 1;
	return d->ir->ast->nodes[fn->decl].line;
}

static const char *dup_sym (Arena *a, const char *s, uint16_t len)
{
	char *p = arena_alloc(a, (size_t)len + 1);

	memcpy(p, s, len);
	p[len] = '\0';
	return p;
}

static const char *resolve_iface_extern (Destroyer *d, const char *s, uint16_t len)
{
	IR *ir = d->ir;
	IRFn nf = {0};

	nf.name = (char *)dup_sym(ir->arena, s, len);
	nf.sym = nf.name;
	nf.len = len;
	nf.ret_type = TYPE_VOID;
	nf.param_count = 1;
	nf.is_extern = 1;
	nf.decl = NO_NODE;
	uint32_t idx = push_fn(ir, &nf);
	return ir->fns[idx].sym;
}

static const char *resolve_iface_sym (Destroyer *d, const char *s, uint16_t len, uint16_t line)
{
	IR *ir = d->ir;
	uint32_t found = destroy_fn_by_sym(d, s, len);

	if (found != NO_REG) {
		IRFn *fn = ir->fns + found;
		int known;
		TypeId t = fn_first_param(d, fn, &known);
		uint32_t slots = struct_eightbytes(t) ? struct_eightbytes(t)
				: 1u + (uint32_t)type_dyn_rank(t);

		if (known && fn->param_count != slots) {
			error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ line, 1, 1 },
					"release function '%.*s' in interface must take exactly one argument",
					(int)len, s);
			return NULL;
		}
		if (!fn_param_ptr_like(d, fn)) {
			error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ line, 1, 1 },
					"release function '%.*s' in interface must take a pointer argument",
					(int)len, s);
			return NULL;
		}
		return fn->sym;
	}
	if (len >= 4 && memcmp(s, "_r2_", 4) == 0) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ line, 1, 1 },
				"unknown release function '%.*s' in interface", (int)len, s);
		return NULL;
	}
	return resolve_iface_extern(d, s, len);
}

static const char *default_release (IR *ir)
{
	if (ir->dealloc_fn != NO_REG) return ir->fns[ir->dealloc_fn].sym;
	return "free";
}

static void try_cand (Destroyer *d, uint32_t node, uint32_t *found, uint32_t *count)
{
	AST *ast = d->ir->ast;
	ASTNode *n = ast->nodes + node;

	if (n->sym == NO_SYMBOL) return;
	if (!(n->flags & (NODE_FLAG_PUB | NODE_FLAG_EXPORT))
			&& n->type != NODE_EXTERN_FN_DEC) return;
	Symbol *s = d->ir->symtab->symbols + n->sym;
	if (s->ir_id == NO_REG || s->ir_id >= d->ir->fn_count) return;
	int known;
	TypeId t = fn_first_param(d, d->ir->fns + s->ir_id, &known);
	uint32_t slots = struct_eightbytes(t) ? struct_eightbytes(t)
			: 1u + (uint32_t)type_dyn_rank(t);

	if (known && d->ir->fns[s->ir_id].param_count != slots) return;
	if (!fn_param_ptr_like(d, d->ir->fns + s->ir_id)) return;
	*found = node;
	(*count)++;
}

static void scan_local (Destroyer *d, const char *name, uint16_t len,
		uint32_t *found, uint32_t *count)
{
	AST *ast = d->ir->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		if (n->flags & NODE_FLAG_IMPORTED) continue;
		if (!n->str || n->len != len || memcmp(n->str, name, len)) continue;
		try_cand(d, idx, found, count);
	}
}

static void scan_module (Destroyer *d, ImportModule *m, const char *name,
		uint16_t len, uint32_t *found, uint32_t *count)
{
	for (uint16_t i = 0; i < m->item_count; i++) {
		ImportedDecl *it = m->items + i;

		if (it->len != len || memcmp(it->name, name, len)) continue;
		ASTNode *n = d->ir->ast->nodes + it->node;
		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		try_cand(d, it->node, found, count);
	}
}

static uint16_t resolve_scan_name (Destroyer *d, const char *name, uint16_t len,
		uint32_t *found, uint32_t *count)
{
	uint32_t mod = 0;
	uint16_t sep = 0;

	if (imports_qualified_module(d->sema, name, len, &mod, &sep)) {
		scan_module(d, d->sema->modules + mod, name + sep + 2,
				(uint16_t)(len - sep - 2), found, count);
		if (!*count) {
			uint32_t origin;

			if (imports_reexport_module(d->sema, d->sema->modules + mod,
					name + sep + 2, (uint16_t)(len - sep - 2), &origin))
				scan_module(d, d->sema->modules + origin,
						name + sep + 2,
						(uint16_t)(len - sep - 2), found, count);
		}
	} else {
		scan_local(d, name, len, found, count);
		ImportedDecl *item;
		uint32_t m;

		if (!*count && imports_bound_item(d->sema, name, len, &m, &item))
			scan_module(d, d->sema->modules + m, name, len, found, count);
	}
	return sep;
}

static const char *resolve_source_name (Destroyer *d, const char *name, uint16_t len,
		uint16_t line, uint16_t col)
{
	uint32_t found = NO_NODE;
	uint32_t count = 0;
	uint16_t sep = resolve_scan_name(d, name, len, &found, &count);
	if (count != 1) {
		int priv = 0;

		if (!count && !sep) {
			AST *ast = d->ir->ast;

			for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE
					&& !priv; idx = ast->nodes[idx].next_bro) {
				ASTNode *n = ast->nodes + idx;

				if ((n->type == NODE_FN_DEC || n->type == NODE_EXTERN_FN_DEC)
						&& !(n->flags & NODE_FLAG_IMPORTED) && n->str
						&& n->len == len && !memcmp(n->str, name, len))
					priv = 1;
			}
		}
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ line, col, 1 },
				count ? "ambiguous release function '%.*s'"
				: priv ? "release function '%.*s' must be 'pub' or 'extern'"
				: "unknown release function '%.*s'", (int)len, name);
		return NULL;
	}
	Symbol *s = d->ir->symtab->symbols + d->ir->ast->nodes[found].sym;
	return d->ir->fns[s->ir_id].sym;
}

static TypeFx *fx_cmp_base;

static int fx_cmp (const void *a, const void *b)
{
	uint32_t ia = *(const uint32_t *)a;
	uint32_t ib = *(const uint32_t *)b;
	TypeFx *x = fx_cmp_base + ia;
	TypeFx *y = fx_cmp_base + ib;

	if (x->node != y->node) return x->node < y->node ? -1 : 1;
	if (x->level != y->level) return x->level < y->level ? -1 : 1;
	return ia < ib ? -1 : ia > ib;
}

static void fx_sort (Destroyer *d)
{
	TypeFx *fx = d->ir->type_fx;
	uint32_t n = d->ir->type_fx_count;

	if (n < 2) return;
	uint32_t *idx = arena_alloc(d->ir->arena, sizeof(uint32_t) * n);
	TypeFx *sorted = arena_alloc(d->ir->arena, sizeof(TypeFx) * n);

	for (uint32_t i = 0; i < n; i++) idx[i] = i;
	fx_cmp_base = fx;
	qsort(idx, n, sizeof(uint32_t), fx_cmp);
	for (uint32_t i = 0; i < n; i++) sorted[i] = fx[idx[i]];
	memcpy(fx, sorted, sizeof(TypeFx) * n);
}

static uint32_t fx_lo (Destroyer *d, uint32_t node)
{
	uint32_t lo = 0;
	uint32_t hi = d->ir->type_fx_count;

	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;

		if (d->ir->type_fx[mid].node < node) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}

static TypeFx *fx_at (Destroyer *d, uint32_t node, uint16_t level)
{
	uint32_t i = fx_lo(d, node);

	while (i < d->ir->type_fx_count && d->ir->type_fx[i].node == node) {
		if (d->ir->type_fx[i].level == level) return d->ir->type_fx + i;
		i++;
	}
	return NULL;
}

static int has_fx (Destroyer *d, uint32_t node)
{
	uint32_t i = fx_lo(d, node);

	return i < d->ir->type_fx_count && d->ir->type_fx[i].node == node;
}

static int bad_level (Destroyer *d, uint32_t node)
{
	uint32_t i = fx_lo(d, node);

	while (i < d->ir->type_fx_count && d->ir->type_fx[i].node == node) {
		if (d->ir->type_fx[i].level > 1) return 1;
		i++;
	}
	return 0;
}

static int decl_marked (Destroyer *d, ASTNode *args, uint32_t ret_idx)
{
	if (args->fx != FX_MARK_NONE) return 1;
	for (uint32_t p = args->child; p != NO_NODE; p = d->ir->ast->nodes[p].next_bro)
		if (has_fx(d, p)) return 1;
	if (has_fx(d, ret_idx)) return 1;
	for (uint32_t r = d->ir->ast->nodes[ret_idx].child; r != NO_NODE;
			r = d->ir->ast->nodes[r].next_bro)
		if (has_fx(d, r)) return 1;
	return 0;
}

static int pointer_base (TypeId t, TypeId *out)
{
	t = type_repr(t);
	if (type_kind(t) != TK_PTR) return 0;
	*out = types[t].base;
	return *out != TYPE_VOID;
}

static void ensure_param_annot (IR *ir, IRFn *fn)
{
	if (fn->param_annot) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_annot = arena_alloc(ir->arena, n);
	memset(fn->param_annot, 0, n);
}

static void ensure_param_releases (IR *ir, IRFn *fn)
{
	if (fn->param_releases) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_releases = arena_alloc(ir->arena, sizeof(char *) * n);
	memset(fn->param_releases, 0, sizeof(char *) * n);
}

static void ensure_param_cells (IR *ir, IRFn *fn)
{
	if (fn->param_cell) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_cell = arena_alloc(ir->arena, n);
	fn->param_cell_type = arena_alloc(ir->arena, sizeof(TypeId) * n);
	fn->param_cell_release = arena_alloc(ir->arena, sizeof(char *) * n);
	memset(fn->param_cell, 0, n);
	memset(fn->param_cell_type, 0, sizeof(TypeId) * n);
	memset(fn->param_cell_release, 0, sizeof(char *) * n);
}

static void ensure_ret_annot (IR *ir, IRFn *fn, uint32_t n)
{
	if (fn->ret_annot) return;
	fn->ret_annot = arena_alloc(ir->arena, n ? n : 1);
	memset(fn->ret_annot, 0, n ? n : 1);
}

static void ensure_ret_cells (IR *ir, IRFn *fn, uint32_t n)
{
	if (fn->ret_cell) return;
	fn->ret_cell = arena_alloc(ir->arena, n);
	fn->ret_cell_release = arena_alloc(ir->arena, sizeof(char *) * n);
	memset(fn->ret_cell, 0, n);
	memset(fn->ret_cell_release, 0, sizeof(char *) * n);
}

static const char *marker_release (Destroyer *d, IRFn *fn, TypeFx *fx, uint16_t line, uint16_t col)
{
	if (!fx->fn) return default_release(d->ir);
	if (fx->fn_len == 6 && memcmp(fx->fn, "delete", 6) == 0) return NULL;
	if (fx->fn_len == 4 && memcmp(fx->fn, "drop", 4) == 0) return NULL;
	int imported = (d->ir->ast->nodes[fn->decl].flags & NODE_FLAG_IMPORTED) != 0;

	return imported ? resolve_iface_sym(d, fx->fn, fx->fn_len, line)
			: resolve_source_name(d, fx->fn, fx->fn_len, line, col);
}

static void apply_param_cell (Destroyer *d, IRFn *fn, ASTNode *pn, TypeFx *cell, uint32_t slot)
{
	TypeId pointee = TYPE_VOID;
	int is_del = cell->fn && cell->fn_len == 6 && memcmp(cell->fn, "delete", 6) == 0;
	int is_drop = cell->fn && cell->fn_len == 4 && memcmp(cell->fn, "drop", 4) == 0;

	if (is_del || is_drop) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"'own(delete)'/'own(drop)' cannot be applied to the pointee");
		return;
	}
	if (!pointer_base(pn->data_type, &pointee)) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"pointee ownership marker requires a pointer parameter");
		return;
	}
	if (cell->mark == FX_MARK_OWNS && !type_ptr_like(pointee)) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"pointee 'own' requires a pointer pointee");
		return;
	}
	ensure_param_cells(d->ir, fn);
	if (slot >= fn->param_count) return;
	if (cell->mark == FX_MARK_BORROW) {
		fn->param_cell[slot] = 3;
		return;
	}
	if (cell->mark == FX_MARK_CONSUME) {
		fn->param_cell[slot] = 1;
		return;
	}
	fn->param_cell[slot] = 2;
	fn->param_cell_type[slot] = pointee;
	fn->param_cell_release[slot] = marker_release(d, fn, cell, pn->line, pn->col);
}

static uint8_t param_effect_of (Destroyer *d, IRFn *fn, ASTNode *pn, TypeFx *fx,
		uint32_t slot)
{
	if (!fx) return type_ptr_like(pn->data_type) ? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
	if (fx->mark == FX_MARK_BORROW) return IR_EFFECT_NONE;
	if (fx->mark == FX_MARK_CONSUME) return IR_EFFECT_RELEASED;
	if (fx->fn && ((fx->fn_len == 6 && memcmp(fx->fn, "delete", 6) == 0)
			|| (fx->fn_len == 4 && memcmp(fx->fn, "drop", 4) == 0))) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"'own(delete)'/'own(drop)' is only allowed on return types");
		return type_ptr_like(pn->data_type) ? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
	}
	if (slot < fn->param_count) {
		ensure_param_releases(d->ir, fn);
		fn->param_releases[slot] = marker_release(d, fn, fx, pn->line, pn->col);
	}
	return IR_EFFECT_RELEASED;
}

static void apply_one_param (Destroyer *d, IRFn *fn, ASTNode *pn, uint32_t slot)
{
	uint32_t node = (uint32_t)(pn - d->ir->ast->nodes);
	TypeFx *fx = fx_at(d, node, 0);
	TypeFx *cell = fx_at(d, node, 1);
	uint8_t eff;

	if (pn->flags & NODE_FLAG_SELF) return;
	if (bad_level(d, node))
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"ownership markers only apply to two pointer levels");
	if ((pn->flags & NODE_FLAG_REF_LOWERED) && fx && !cell
			&& fx->mark != FX_MARK_BORROW) {
		cell = fx;
		fx = NULL;
	}
	eff = param_effect_of(d, fn, pn, fx, slot);
	if (fx && !type_ptr_like(pn->data_type) && !type_is_struct_like(type_repr(pn->data_type)))
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"ownership marker on non-pointer parameter '%.*s'",
				(int)pn->len, pn->str);
	if (slot < fn->param_count) {
		fn->param_effects[slot] = eff;
		if (fx || cell) {
			ensure_param_annot(d->ir, fn);
			if (fx) fn->param_annot[slot] |= IR_PARAM_ANNOTATED;
			if (cell) fn->param_annot[slot] |= IR_PARAM_CELL;
		}
	}
	if (cell) apply_param_cell(d, fn, pn, cell, slot);
}

static void ret_marker (Destroyer *d, IRFn *fn, ASTNode *rn, TypeFx *fx, uint8_t *eff, const char **rel)
{
	int is_del = fx->fn && fx->fn_len == 6 && memcmp(fx->fn, "delete", 6) == 0;
	int is_drop = fx->fn && fx->fn_len == 4 && memcmp(fx->fn, "drop", 4) == 0;
	TypeId canon = type_repr(rn->data_type);
	int ptr = type_ptr_like(rn->data_type);
	int cls = type_kind(canon) == TK_CLASS;
	int cls_ptr = type_kind(canon) == TK_PTR
			&& type_kind(types[canon].base) == TK_CLASS
			&& class_destroy_sym(d, types[canon].base) != NO_SYMBOL;

	if (fx->mark != FX_MARK_OWNS) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"only 'own' is allowed on return types");
	} else if (is_del) {
		if (!cls_ptr) error_report(d->sema->err, ERR_ERROR,
				(ErrorLoc){ rn->line, rn->col, 1 },
				"'own(delete)' requires a pointer to a class with a destructor");
		else {
			*eff = IR_RET_DELETE;
			*rel = default_release(d->ir);
		}
	} else if (is_drop) {
		if (!cls && !cls_ptr) error_report(d->sema->err, ERR_ERROR,
				(ErrorLoc){ rn->line, rn->col, 1 },
				"'own(drop)' requires a class return type");
		else *eff = IR_RET_DROP;
	} else if (cls) {
		*eff = IR_RET_DROP;
	} else if (!ptr && !type_is_struct_like(canon)) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"'own' requires a pointer or class return type");
	} else if (type_is_struct_like(canon) && !fx->fn) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"'own' on a struct return requires a release function");
	} else {
		*rel = marker_release(d, fn, fx, rn->line, rn->col);
		*eff = cls_ptr ? IR_RET_DELETE : IR_RET_RELEASE;
	}
}

static void apply_ret_cell_ptr (Destroyer *d, IRFn *fn, const char *rel,
		uint32_t slot, int n)
{
	ensure_ret_cells(d->ir, fn, (uint32_t)n);
	fn->ret_cell[slot] = 1;
	fn->ret_cell_release[slot] = rel;
	ensure_ret_annot(d->ir, fn, (uint32_t)n);
	fn->ret_annot[slot] = 1;
	if (n == 1) fn->ret_effect = IR_RET_NONE;
	else fn->ret_effects[slot] = IR_RET_NONE;
}

static void apply_ret_cell (Destroyer *d, IRFn *fn, ASTNode *rn, TypeFx *cell, uint32_t slot, int n)
{
	TypeId pointee = TYPE_VOID;
	uint8_t eff = IR_RET_NONE;

	if (cell->mark != FX_MARK_OWNS) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"only 'own' is allowed on the pointee");
		return;
	}
	const char *rel = marker_release(d, fn, cell, rn->line, rn->col);
	if (pointer_base(rn->data_type, &pointee) && type_ptr_like(pointee)) {
		apply_ret_cell_ptr(d, fn, rel, slot, n);
		return;
	}
	if (type_kind(type_repr(pointee)) == TK_CLASS)
		eff = class_destroy_sym(d, type_repr(pointee)) != NO_SYMBOL
				? IR_RET_DELETE : IR_RET_RELEASE;
	else if (type_kind(type_repr(pointee)) == TK_STRUCT)
		eff = IR_RET_RELEASE;
	else {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"pointee ownership marker requires a pointer or class pointee");
		return;
	}
	if (n == 1) {
		fn->ret_effect = eff;
		fn->ret_release = rel;
		ensure_ret_annot(d->ir, fn, 1);
		fn->ret_annot[slot] = 1;
		return;
	}
	fn->ret_effects[slot] = eff;
	fn->ret_releases[slot] = rel;
	ensure_ret_annot(d->ir, fn, (uint32_t)n);
	fn->ret_annot[slot] = 1;
}

static void apply_one_ret (Destroyer *d, IRFn *fn, uint32_t node, uint32_t slot, int n)
{
	ASTNode *rn = d->ir->ast->nodes + node;
	TypeFx *fx = fx_at(d, node, 0);
	TypeFx *cell = fx_at(d, node, 1);
	uint8_t eff = IR_RET_NONE;
	const char *rel = NULL;

	if (bad_level(d, node))
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"ownership markers only apply to two pointer levels");
	if (fx && cell) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ rn->line, rn->col, 1 },
				"a return cannot own both the pointer and its pointee");
		return;
	}
	if (fx) ret_marker(d, fn, rn, fx, &eff, &rel);
	if (cell) {
		apply_ret_cell(d, fn, rn, cell, slot, n);
		return;
	}
	if (n == 1) {
		fn->ret_effect = eff;
		fn->ret_release = rel;
		if (fx) {
			ensure_ret_annot(d->ir, fn, 1);
			fn->ret_annot[slot] = 1;
		}
		return;
	}
	fn->ret_effects[slot] = eff;
	fn->ret_releases[slot] = rel;
	if (fx) {
		ensure_ret_annot(d->ir, fn, (uint32_t)n);
		fn->ret_annot[slot] = 1;
	}
}

static void apply_decl_params (Destroyer *d, IRFn *fn, ASTNode *args)
{
	AST *ast = d->ir->ast;
	uint32_t slot = 0;

	for (uint32_t p = args->child; p != NO_NODE; p = ast->nodes[p].next_bro) {
		ASTNode *pn = ast->nodes + p;

		apply_one_param(d, fn, pn, slot);
		uint32_t eight = struct_eightbytes(pn->data_type);

		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
	}
	if (args->flags & NODE_FLAG_VARARG) {
		fn->vararg_effect = args->fx == FX_MARK_CONSUME ? IR_EFFECT_RELEASED
				: (args->fx == FX_MARK_BORROW || fn->is_extern ? IR_EFFECT_NONE
				: IR_EFFECT_ESCAPE);
		fn->has_vararg_effect = 1;
	} else if ((args->flags & NODE_FLAG_VARARG_TYPED) && slot) {
		fn->vararg_effect = fn->param_effects[slot - 1];
		fn->has_vararg_effect = 1;
	}
}

static void apply_decl_effects (Destroyer *d, IRFn *fn)
{
	IR *ir = d->ir;
	ASTNode *decl = ir->ast->nodes + fn->decl;
	ASTNode *args = ir->ast->nodes + decl->child;
	uint32_t ret_idx = args->next_bro;
	int n = ast_ret_count(ir->ast, ret_idx);

	if (!decl_marked(d, args, ret_idx)) return;
	if (!fn->param_effects) {
		fn->effect_count = fn->param_count;
		fn->param_effects = arena_alloc(ir->arena,
				fn->effect_count ? fn->effect_count : 1);
		memset(fn->param_effects, IR_EFFECT_NONE,
				fn->effect_count ? fn->effect_count : 1);
	}
	fn->has_effects = 1;
	apply_decl_params(d, fn, args);
	if (n > 1 && !fn->ret_effects) {
		fn->ret_effects = arena_alloc(ir->arena, n);
		memset(fn->ret_effects, IR_RET_NONE, n);
		fn->ret_releases = arena_alloc(ir->arena, sizeof(char *) * n);
		fn->ret_count = (uint8_t)n;
	}
	for (int i = 0; i < n; i++)
		apply_one_ret(d, fn, ast_ret_at(ir->ast, ret_idx, i), (uint32_t)i, n);
}

static void mark_allocator_pair (Destroyer *d, IRFn *a, IRFn *df)
{
	IR *ir = d->ir;

	a->has_effects = 1;
	a->effect_count = a->param_count;
	if (!a->param_effects) {
		a->param_effects = arena_alloc(ir->arena, a->effect_count ? a->effect_count : 1);
		memset(a->param_effects, IR_EFFECT_NONE, a->effect_count ? a->effect_count : 1);
	}
	a->ret_effect = IR_RET_RELEASE;
	a->ret_release = df->sym;
	ensure_ret_annot(ir, a, 1);
	a->ret_annot[0] = 1;
	df->has_effects = 1;
	df->effect_count = df->param_count;
	if (!df->param_effects) {
		df->param_effects = arena_alloc(ir->arena,
				df->effect_count ? df->effect_count : 1);
		memset(df->param_effects, IR_EFFECT_NONE,
				df->effect_count ? df->effect_count : 1);
	}
	if (df->effect_count) df->param_effects[0] = IR_EFFECT_RELEASED;
}

static void set_allocator_roles (Destroyer *d)
{
	IR *ir = d->ir;

	if (ir->alloc_fn == NO_REG) return;
	IRFn *a = ir->fns + ir->alloc_fn;
	IRFn *df = ir->fns + ir->dealloc_fn;

	if (a->param_count != 1 || !fn_param_int_like(d, a)
			|| type_kind(type_repr(a->ret_type)) != TK_PTR) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ fn_line(d, a), 1, 1 },
				"'allocator' function '%.*s' must take a size argument"
				" and return a pointer", (int)a->len, a->name);
		return;
	}
	if (df->param_count != 1 || !fn_param_ptr_like(d, df)) {
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ fn_line(d, df), 1, 1 },
				"'deallocator' function '%.*s' must take exactly one"
				" pointer argument", (int)df->len, df->name);
		return;
	}
	mark_allocator_pair(d, a, df);
}

static void resolve_global_releases (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t g = 0; g < ir->global_count; g++) {
		const char *sym = ir->globals[g].release_sym;

		if (!sym) continue;
		ir->globals[g].release_sym = resolve_iface_sym(d, sym,
				(uint16_t)strlen(sym), 1);
	}
}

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

static void apply_family_effects (Destroyer *d)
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

static void extern_vararg_defaults (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;
		uint32_t args;

		if (!fn->is_extern || fn->has_vararg_effect) continue;
		if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) continue;
		args = ir->ast->nodes[fn->decl].child;
		if (args == NO_NODE) continue;
		if (ir->ast->nodes[args].flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
			fn->vararg_effect = IR_EFFECT_NONE;
			fn->has_vararg_effect = 1;
		}
	}
}

static int release_known (Destroyer *d, const char *sym)
{
	IR *ir = d->ir;

	if (!sym || strcmp(sym, "free") == 0) return 1;
	for (uint32_t i = 0; i < ir->fn_count; i++)
		if (strcmp(ir->fns[i].sym, sym) == 0) return 1;
	return 0;
}

static void check_release (Destroyer *d, IRFn *fn, const char *sym)
{
	if (release_known(d, sym)) return;
	error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ fn_line(d, fn), 1, 1 },
			"unknown release function '%s'", sym);
}

static void validate_releases (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		check_release(d, fn, fn->ret_release);
		for (uint32_t i = 0; fn->ret_releases && i < fn->ret_count; i++)
			check_release(d, fn, fn->ret_releases[i]);
		for (uint32_t i = 0; fn->ret_cell_release && i < fn->ret_count; i++)
			check_release(d, fn, fn->ret_cell_release[i]);
		for (uint32_t i = 0; fn->param_releases && i < fn->param_count; i++)
			check_release(d, fn, fn->param_releases[i]);
		for (uint32_t i = 0; fn->param_cell_release && i < fn->param_count; i++)
			check_release(d, fn, fn->param_cell_release[i]);
	}
}

void compute_effects (Destroyer *d)
{
	IR *ir = d->ir;

	fx_sort(d);
	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) continue;
		ASTNode *n = ir->ast->nodes + fn->decl;

		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		if (n->type == NODE_FN_DEC && (n->flags & NODE_FLAG_METHOD))
			set_self_effect(d, fn, n);
		apply_decl_effects(d, fn);
	}
	apply_family_effects(d);
	extern_vararg_defaults(d);
	set_allocator_roles(d);
	resolve_global_releases(d);
	validate_releases(d);
}

const char *defer_release_name (Destroyer *d, uint32_t idx)
{
	IRDefer *df = d->ir->defers + idx;

	if (df->direct_release) return df->direct_release;
	if (df->syn_fn != NO_REG) return d->ir->fns[df->syn_fn].sym;
	return NULL;
}

char *defer_syn_name (Destroyer *d, uint32_t idx, IRDefer *df)
{
	IR *ir = d->ir;
	IRFn *src = ir->fns + df->fn;
	const char *mod = ir->mod ? ir->mod : "m";
	const char *fmt = "_r2_d_%s_%u%.*s_%u%.*s_%u";
	int n = snprintf(NULL, 0, fmt, mod, (unsigned)src->len,
			(int)src->len, src->name, (unsigned)df->var_len,
			(int)df->var_len, df->var_name, (unsigned)idx);
	char *name = arena_alloc(ir->arena, (size_t)n + 1);

	snprintf(name, (size_t)n + 1, fmt, mod, (unsigned)src->len,
			(int)src->len, src->name, (unsigned)df->var_len,
			(int)df->var_len, df->var_name, (unsigned)idx);
	return name;
}

static TypeId syn_word_type (TypeId t, uint32_t i)
{
	TypeKind k = type_kind(type_repr(t));

	if (k == TK_STRUCT && struct_eightbytes(t)) return TYPE_u64;
	if (type_dyn_rank(t) > 0) return i == 0 ? type_ptr_to(type_flat_element(t)) : TYPE_i64;
	if (k == TK_STRUCT) return type_ptr_to(t);
	if (k == TK_ARRAY) return type_ptr_to(type_flat_element(t));
	return t;
}

static int syn_slot_style (IR *ir, IRDefer *df)
{
	for (uint32_t k = 0; k < df->body_count; k++) {
		IRInstr *in = ir->instrs + df->body_start + k;

		if (in->op == IR_ADDR_LOCAL && in->src1 == df->var_reg) return 1;
	}
	return 0;
}

static uint32_t syn_emit_slot_params (Destroyer *d, IRDefer *df, uint32_t *pregs, uint32_t words)
{
	IR *ir = d->ir;
	uint32_t slot = new_reg(ir, df->var_type);
	uint32_t addr = new_reg(ir, TYPE_i64);
	TypeId wt0 = syn_word_type(df->var_type, 0);

	make_addr_local(ir, addr, slot, df->var_type);
	if (words == 1 && type_kind(type_repr(wt0)) == TK_PTR && type_is_aggregate(df->var_type)) {
		gen_copy(ir, addr, pregs[0], df->var_type);
		return slot;
	}
	uint64_t off = 0;

	for (uint32_t i = 0; i < words; i++) {
		make_str_ptr(ir, add_offset(ir, addr, off), pregs[i], syn_word_type(df->var_type, i));
		off += 8;
	}
	return slot;
}

static uint32_t syn_emit_params (Destroyer *d, IRDefer *df, IRFn *src, int32_t *map, uint32_t src_regs)
{
	IR *ir = d->ir;
	uint32_t words = struct_eightbytes(df->var_type) ? struct_eightbytes(df->var_type)
			: 1u + (uint32_t)type_dyn_rank(df->var_type);
	uint32_t *pregs = arena_alloc(ir->arena, sizeof(uint32_t) * (words ? words : 1));

	for (uint32_t i = 0; i < words; i++) {
		IRInstr in = {0};

		pregs[i] = new_reg(ir, syn_word_type(df->var_type, i));
		in.op = IR_PARAM;
		in.dst = pregs[i];
		in.src1 = NO_REG;
		in.src2 = NO_REG;
		in.target = i;
		in.data_type = syn_word_type(df->var_type, i);
		push_instr_origin(ir, &in, IR_ORIGIN_NONE, NO_REG);
	}
	if (syn_slot_style(ir, df)) return syn_emit_slot_params(d, df, pregs, words);
	uint32_t pos = NO_REG;
	uint32_t pi = 0;

	for (uint32_t at = src->start; at < src->start + src->count && ir->instrs[at].op == IR_PARAM; at++) {
		if (ir->instrs[at].dst == df->var_reg) pos = pi;
		if (pos != NO_REG && pi - pos < words && ir->instrs[at].dst < src_regs)
			map[ir->instrs[at].dst] = (int32_t)pregs[pi - pos];
		pi++;
	}
	return pregs[0];
}

static void syn_copy_body (Destroyer *d, IRDefer *df, uint32_t src_regs, TypeId *src_types, uint8_t *src_addr, int32_t *map, uint32_t param)
{
	IR *ir = d->ir;
	uint32_t lcount0 = ir->label_count;
	uint32_t *lmap = arena_alloc(ir->arena, sizeof(uint32_t) * (lcount0 ? lcount0 : 1));

	memset(lmap, 0xFF, sizeof(uint32_t) * (lcount0 ? lcount0 : 1));
	if (df->var_reg < src_regs && map[df->var_reg] < 0) map[df->var_reg] = (int32_t)param;
	for (uint32_t k = 0; k < df->body_count; k++) {
		IRInstr *in = ir->instrs + df->body_start + k;

		if (in->op == IR_LABEL && in->target < lcount0 && lmap[in->target] == NO_LABEL)
			lmap[in->target] = ir->label_count++;
	}
	for (uint32_t k = 0; k < df->body_count; k++) {
		uint32_t at = df->body_start + k;
		IRInstr c = ir->instrs[at];
		uint32_t *fp[3] = { &c.dst, &c.src1, &c.src2 };

		if (c.op == IR_LABEL) c.target = lmap[c.target];
		else if ((c.op == IR_JMP || c.op == IR_JZ || c.op == IR_JNZ)
				&& c.target < lcount0 && lmap[c.target] != NO_LABEL)
			c.target = lmap[c.target];
		for (uint32_t j = 0; j < 3; j++) {
			uint32_t old = *fp[j];

			if (old == NO_REG || old >= src_regs) continue;
			if (map[old] < 0) map[old] = (int32_t)new_reg(ir, src_types[old]);
			*fp[j] = (uint32_t)map[old];
		}
		if (c.op == IR_SELECT && c.cond != NO_REG && c.cond < src_regs) {
			if (map[c.cond] < 0) map[c.cond] = (int32_t)new_reg(ir, src_types[c.cond]);
			c.cond = (uint32_t)map[c.cond];
		}
		push_instr_origin(ir, &c, ir->origins[at], ir->origin_ids[at]);
	}
	if (!ir->addressed || !src_addr) return;
	for (uint32_t r = 0; r < src_regs; r++)
		if (map[r] >= 0 && src_addr[r]) ir->addressed[map[r]] = 1;
}

static uint32_t syn_setup_fn (IR *ir, IRDefer *df, char *name)
{
	IRFn fn = {0};

	fn.name = name;
	fn.sym = name;
	fn.len = (uint16_t)strlen(name);
	fn.ret_type = TYPE_VOID;
	fn.param_count = struct_eightbytes(df->var_type) ? struct_eightbytes(df->var_type)
			: 1u + (uint32_t)type_dyn_rank(df->var_type);
	fn.is_pub = ir->fns[df->fn].is_pub;
	fn.is_syn = 1;
	fn.no_tail = 1;
	fn.decl = NO_NODE;
	fn.destroy_sym = NO_SYMBOL;
	fn.sret = NO_REG;
	uint32_t fidx = push_fn(ir, &fn);

	ir->reg_count = 0;
	ir->reg_types = NULL;
	ir->reg_type_cap = 0;
	ir->addressed = NULL;
	ir->addressed_cap = 0;
	ir->no_tail = 0;
	ir->temp_count = 0;
	ir->loop_count = 0;
	ir->defer_depth = 0;
	ir->cur_fn = fidx;
	ir->sret = NO_REG;
	ir->desc_epoch++;
	ir->cur_line = df->line;
	ir->cur_col = df->col;
	ir->fns[fidx].start = ir->instr_count;
	return fidx;
}

static void syn_finish_fn (IR *ir, uint32_t idx, uint32_t fidx)
{
	IRInstr ri = {0};
	IRFn *nf = ir->fns + fidx;

	ri.op = IR_RET;
	ri.dst = NO_REG;
	ri.src1 = NO_REG;
	ri.src2 = NO_REG;
	ri.data_type = TYPE_VOID;
	push_instr_origin(ir, &ri, IR_ORIGIN_NONE, NO_REG);
	nf->count = ir->instr_count - nf->start;
	nf->reg_count = ir->reg_count;
	nf->reg_cap = ir->reg_type_cap;
	nf->addressed_cap = ir->addressed_cap;
	nf->reg_types = ir->reg_types;
	nf->addressed = ir->addressed;
	ir->defers[idx].syn_fn = fidx;
}

static uint32_t create_syn_fn (Destroyer *d, uint32_t idx)
{
	IR *ir = d->ir;
	IRDefer *df = ir->defers + idx;
	IRFn *src = ir->fns + df->fn;
	uint32_t src_regs = src->reg_count;
	TypeId *src_types = src->reg_types;
	uint8_t *src_addr = src->addressed;
	char *name = defer_syn_name(d, idx, df);
	int32_t *map = arena_alloc(ir->arena, sizeof(int32_t) * (src_regs ? src_regs : 1));

	for (uint32_t i = 0; i < src_regs; i++) map[i] = -1;
	uint32_t fidx = syn_setup_fn(ir, df, name);
	uint32_t param = syn_emit_params(d, df, ir->fns + df->fn, map, src_regs);

	syn_copy_body(d, df, src_regs, src_types, src_addr, map, param);
	syn_finish_fn(ir, idx, fidx);
	return fidx;
}

static int create_syn_defers (Destroyer *d)
{
	IR *ir = d->ir;
	int created = 0;

	if (d->defer_mode == DESTROY_BLOCK) return 0;
	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!df->smart || !df->returns_value || df->direct_release) continue;
		if (df->syn_fn != NO_REG) continue;
		IRFn *fn = ir->fns + df->fn;

		if (fn->ret_annot && df->ret_slot < (fn->ret_count > 1 ? fn->ret_count : 1)
				&& fn->ret_annot[df->ret_slot])
			continue;
		create_syn_fn(d, i);
		created = 1;
	}
	return created;
}

static int summarizable (Destroyer *d, uint32_t f)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + f;
	ASTNode *n;

	if (fn->is_extern || f == ir->init_fn || f == ir->destroy_fn) return 0;
	if (fn->count < 2 || fn->decl == NO_NODE || fn->decl >= ir->ast->count) return 0;
	n = ir->ast->nodes + fn->decl;
	if (n->type != NODE_FN_DEC || (n->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
		return 0;
	if (d->defer_mode == DESTROY_BLOCK)
		for (uint32_t i = 0; i < ir->defer_count; i++)
			if (ir->defers[i].fn == f) return 0;
	return 1;
}

static int any_param_annotated (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (fn->is_extern || fn->decl == NO_NODE || fn->decl >= ir->ast->count) continue;
		if (ir->ast->nodes[fn->decl].type != NODE_FN_DEC) continue;
		for (uint32_t i = 0; fn->param_annot && i < fn->param_count; i++)
			if (fn->param_annot[i] & (IR_PARAM_ANNOTATED | IR_PARAM_CELL))
				return 1;
		for (uint32_t i = 0; fn->ret_annot
				&& i < (fn->ret_count > 1 ? fn->ret_count : 1u); i++)
			if (fn->ret_annot[i]) return 1;
	}
	return 0;
}

typedef struct SumWork {
	uint32_t *starts;
	uint32_t *callers;
	uint32_t *cursor;
	uint8_t *summ;
	uint8_t *dirty;
	uint32_t *queue;
	uint32_t qn;
	uint32_t *ind_list;
	uint32_t ind_n;
} SumWork;

static void wl_scan_calls (Destroyer *d, SumWork *w, uint32_t f, int fill)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + f;

	for (uint32_t k = 0; k < fn->count; k++) {
		IRInstr *in = ir->instrs + fn->start + k;
		uint32_t g;

		if (in->op == IR_CALL_IND) {
			if (!fill && !w->dirty[f]) {
				w->dirty[f] = 1;
				w->ind_list[w->ind_n++] = f;
			}
			continue;
		}
		if (in->op != IR_CALL) continue;
		g = in->target;
		if (g >= ir->fn_count || !w->summ[g]) continue;
		if (fill) w->callers[w->cursor[g]++] = f;
		else w->starts[g + 1]++;
	}
}

static void wl_build (Destroyer *d, SumWork *w)
{
	IR *ir = d->ir;
	uint32_t n = ir->fn_count;

	w->starts = arena_alloc(ir->arena, sizeof(uint32_t) * (n + 1));
	w->cursor = arena_alloc(ir->arena, sizeof(uint32_t) * (n ? n : 1));
	w->summ = arena_alloc(ir->arena, n ? n : 1);
	w->dirty = arena_alloc(ir->arena, n ? n : 1);
	w->queue = arena_alloc(ir->arena, sizeof(uint32_t) * (n ? n : 1));
	w->ind_list = arena_alloc(ir->arena, sizeof(uint32_t) * (n ? n : 1));
	memset(w->starts, 0, sizeof(uint32_t) * (n + 1));
	for (uint32_t f = 0; f < n; f++) w->summ[f] = (uint8_t)summarizable(d, f);
	for (uint32_t f = 0; f < n; f++) wl_scan_calls(d, w, f, 0);
	for (uint32_t f = 0; f < n; f++) w->starts[f + 1] += w->starts[f];
	w->callers = arena_alloc(ir->arena,
			sizeof(uint32_t) * (w->starts[n] ? w->starts[n] : 1));
	memcpy(w->cursor, w->starts, sizeof(uint32_t) * n);
	for (uint32_t f = 0; f < n; f++) wl_scan_calls(d, w, f, 1);
	memset(w->dirty, 0, n);
}

static void wl_mark (SumWork *w, uint32_t f)
{
	if (!w->summ[f] || w->dirty[f]) return;
	w->dirty[f] = 1;
	w->queue[w->qn++] = f;
}

static void wl_propagate (SumWork *w, uint32_t f)
{
	for (uint32_t i = w->starts[f]; i < w->starts[f + 1]; i++)
		wl_mark(w, w->callers[i]);
	for (uint32_t i = 0; i < w->ind_n; i++) wl_mark(w, w->ind_list[i]);
}

static void wl_drain (Destroyer *d, SumWork *w)
{
	uint32_t cap = (d->ir->fn_count + 2) * (d->ir->fn_count ? d->ir->fn_count : 1);

	while (w->qn && cap) {
		uint32_t f = w->queue[--w->qn];
		int changed;

		w->dirty[f] = 0;
		cap--;
		d->ident_count = 0;
		d->insert_count = 0;
		changed = analyze_summary(d, f);
		if (changed) wl_propagate(w, f);
	}
}

static void summarize_worklist (Destroyer *d)
{
	for (int iter = 0; iter < 4; iter++) {
		SumWork w;

		memset(&w, 0, sizeof(w));
		wl_build(d, &w);
		for (uint32_t f = 0; f < d->ir->fn_count; f++) wl_mark(&w, f);
		wl_drain(d, &w);
		if (!create_syn_defers(d)) break;
	}
}

void summarize_effects (Destroyer *d)
{
	compute_effects(d);
	alloc_ident_table(d);
	if (d->defer_mode == DESTROY_BLOCK && d->skip_summaries
			&& !any_param_annotated(d))
		return;
	summarize_worklist(d);
	if (any_param_annotated(d)) {
		d->check_contracts = 1;
		d->ident_count = 0;
		d->insert_count = 0;
		for (uint32_t f = 0; f < d->ir->fn_count; f++)
			if (summarizable(d, f)) analyze_summary(d, f);
		d->check_contracts = 0;
	}
	d->ident_count = 0;
	d->insert_count = 0;
}
