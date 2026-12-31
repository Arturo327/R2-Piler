#include "destroy/destroy.h"
#include "destroy/effects_internal.h"
#include "ir/internal.h"
#include "sema/common.h"

#include <string.h>

uint32_t fx_lo (Destroyer *d, uint32_t node)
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

TypeFx *fx_at (Destroyer *d, uint32_t node, uint16_t level)
{
	uint32_t i = fx_lo(d, node);

	while (i < d->ir->type_fx_count && d->ir->type_fx[i].node == node) {
		if (d->ir->type_fx[i].level == level) return d->ir->type_fx + i;
		i++;
	}
	return NULL;
}

int has_fx (Destroyer *d, uint32_t node)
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

void ensure_param_annot (IR *ir, IRFn *fn)
{
	if (fn->param_annot) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_annot = arena_alloc(ir->arena, n);
	memset(fn->param_annot, 0, n);
}

void ensure_param_releases (IR *ir, IRFn *fn)
{
	if (fn->param_releases) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_releases = arena_alloc(ir->arena, sizeof(char *) * n);
	memset(fn->param_releases, 0, sizeof(char *) * n);
}

void ensure_param_cells (IR *ir, IRFn *fn)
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

void ensure_ret_annot (IR *ir, IRFn *fn, uint32_t n)
{
	if (fn->ret_annot) return;
	fn->ret_annot = arena_alloc(ir->arena, n ? n : 1);
	memset(fn->ret_annot, 0, n ? n : 1);
}

void ensure_ret_cells (IR *ir, IRFn *fn, uint32_t n)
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

static uint8_t param_effect_of (Destroyer *d, IRFn *fn, ASTNode *pn, TypeFx *fx, uint32_t slot)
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

	if (pn->flags & NODE_FLAG_SELF) return;
	if (bad_level(d, node))
		error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ pn->line, pn->col, 1 },
				"ownership markers only apply to two pointer levels");
	if ((pn->flags & NODE_FLAG_REF_LOWERED) && fx && !cell
			&& fx->mark != FX_MARK_BORROW) {
		cell = fx;
		fx = NULL;
	}
	uint8_t eff = param_effect_of(d, fn, pn, fx, slot);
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
		if (fx && fx->mark == FX_MARK_OWNS && fx->fn && fx->fn_len
				&& !(fx->fn_len == 6 && memcmp(fx->fn, "delete", 6) == 0)
				&& !(fx->fn_len == 4 && memcmp(fx->fn, "drop", 4) == 0))
			fn->param_annot[slot] |= IR_PARAM_OWN_FN;
	}
	if (cell) apply_param_cell(d, fn, pn, cell, slot);
}

static void decl_bad (Destroyer *d, ASTNode *n, const char *msg)
{
	error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ n->line, n->col, 1 },
			"%s", msg);
}

static int ret_cls_ptr (Destroyer *d, TypeId canon)
{
	return type_kind(canon) == TK_PTR
			&& type_kind(types[canon].base) == TK_CLASS
			&& class_destroy_sym(d, types[canon].base) != NO_SYMBOL;
}

static int legacy_ret_destroy (Destroyer *d, IRFn *fn, uint32_t slot)
{
	ImportFx *m;

	if (!fn->sym || !d->sema->import_fx_count) return 0;
	m = sema_find_import_fx(d->sema, fn->sym, (uint16_t)strlen(fn->sym));
	return m && slot < m->ret_count && m->ret_present && m->ret_present[slot];
}

static void ret_marker (RetCellSpec *sp)
{
	Destroyer *d = sp->d;
	IRFn *fn = sp->fn;
	ASTNode *rn = sp->rn;
	TypeFx *fx = sp->fx;
	int is_del = fx->fn && fx->fn_len == 6 && memcmp(fx->fn, "delete", 6) == 0;
	int is_drop = fx->fn && fx->fn_len == 4 && memcmp(fx->fn, "drop", 4) == 0;
	TypeId canon = type_repr(rn->data_type);
	int ptr = type_ptr_like(rn->data_type);
	int cls = type_kind(canon) == TK_CLASS;
	int cls_ptr = ret_cls_ptr(d, canon);

	if (fx->mark != FX_MARK_OWNS)
		decl_bad(d, rn, "only 'own' is allowed on return types");
	else if (is_del) {
		if (!cls_ptr && !legacy_ret_destroy(d, fn, sp->slot))
			decl_bad(d, rn, "'own(delete)' requires a pointer to a class with a destructor");
		else {
			*sp->eff = IR_RET_DELETE;
			*sp->rel = default_release(d->ir);
		}
	} else if (is_drop) {
		if (!cls && !cls_ptr)
			decl_bad(d, rn, "'own(drop)' requires a class return type");
		else *sp->eff = IR_RET_DROP;
	} else if (cls) {
		*sp->eff = IR_RET_DROP;
	} else if (!ptr && !type_is_struct_like(canon)) {
		decl_bad(d, rn, "'own' requires a pointer or class return type");
	} else if (type_is_struct_like(canon) && !fx->fn) {
		decl_bad(d, rn, "'own' on a struct return requires a release function");
	} else {
		*sp->rel = marker_release(d, fn, fx, rn->line, rn->col);
		*sp->eff = cls_ptr && !fx->fn ? IR_RET_DELETE : IR_RET_RELEASE;
	}
}

static void apply_ret_cell_ptr (Destroyer *d, IRFn *fn, const char *rel, uint32_t slot, int n)
{
	ensure_ret_cells(d->ir, fn, (uint32_t)n);
	fn->ret_cell[slot] = 1;
	fn->ret_cell_release[slot] = rel;
	ensure_ret_annot(d->ir, fn, (uint32_t)n);
	fn->ret_annot[slot] = 1;
	if (n == 1) fn->ret_effect = IR_RET_NONE;
	else fn->ret_effects[slot] = IR_RET_NONE;
}

static void apply_ret_cell (RetCellSpec *sp)
{
	Destroyer *d = sp->d;
	IRFn *fn = sp->fn;
	ASTNode *rn = sp->rn;
	TypeFx *cell = sp->fx;
	TypeId pointee = TYPE_VOID;
	uint8_t eff = IR_RET_NONE;

	if (cell->mark != FX_MARK_OWNS) {
		decl_bad(d, rn, "only 'own' is allowed on the pointee");
		return;
	}
	const char *rel = marker_release(d, fn, cell, rn->line, rn->col);

	if (pointer_base(rn->data_type, &pointee) && type_ptr_like(pointee)) {
		apply_ret_cell_ptr(d, fn, rel, sp->slot, sp->n);
		return;
	}
	if (type_kind(type_repr(pointee)) == TK_CLASS)
		eff = class_destroy_sym(d, type_repr(pointee)) != NO_SYMBOL
				? IR_RET_DELETE : IR_RET_RELEASE;
	else if (type_kind(type_repr(pointee)) == TK_STRUCT)
		eff = IR_RET_RELEASE;
	else {
		decl_bad(d, rn, "pointee ownership marker requires a pointer or class pointee");
		return;
	}
	if (sp->n == 1) {
		fn->ret_effect = eff;
		fn->ret_release = rel;
		ensure_ret_annot(d->ir, fn, 1);
		fn->ret_annot[sp->slot] = 1;
		return;
	}
	fn->ret_effects[sp->slot] = eff;
	fn->ret_releases[sp->slot] = rel;
	ensure_ret_annot(d->ir, fn, (uint32_t)sp->n);
	fn->ret_annot[sp->slot] = 1;
}

static void apply_decl_ret_write (RetCellSpec *sp, int has_fx)
{
	IRFn *fn = sp->fn;
	uint8_t eff = *sp->eff;
	const char *rel = *sp->rel;

	if (sp->n == 1) {
		fn->ret_effect = eff;
		fn->ret_release = rel;
		if (has_fx) {
			ensure_ret_annot(sp->d->ir, fn, 1);
			fn->ret_annot[sp->slot] = 1;
		}
		return;
	}
	fn->ret_effects[sp->slot] = eff;
	fn->ret_releases[sp->slot] = rel;
	if (has_fx) {
		ensure_ret_annot(sp->d->ir, fn, (uint32_t)sp->n);
		fn->ret_annot[sp->slot] = 1;
	}
}

static void apply_decl_ret (Destroyer *d, IRFn *fn, uint32_t node, uint32_t slot, int n)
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
	RetCellSpec sp = { .d = d, .fn = fn, .rn = rn, .slot = slot, .n = n,
			.eff = &eff, .rel = &rel };

	if (fx) sp.fx = fx;
	if (fx) ret_marker(&sp);
	if (cell) {
		sp.fx = cell;
		apply_ret_cell(&sp);
		return;
	}
	apply_decl_ret_write(&sp, fx != NULL);
}

static int decl_syntactic_extern (IR *ir, IRFn *fn)
{
	if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) return fn->is_extern;
	return ir->ast->nodes[fn->decl].type == NODE_EXTERN_FN_DEC;
}

static int decl_is_imported (IR *ir, uint32_t decl)
{
	ASTNode *n = ir->ast->nodes + decl;

	return (n->flags & NODE_FLAG_IMPORTED) && !(n->flags & NODE_FLAG_C_IMPORT);
}

static void reset_imported_effects (Destroyer *d, IRFn *fn, ASTNode *args)
{
	AST *ast = d->ir->ast;
	uint32_t n = fn->effect_count;
	uint32_t self_slot = NO_REG;
	uint8_t self_eff = IR_EFFECT_NONE;

	if (!decl_is_imported(d->ir, fn->decl) || !fn->param_effects) return;
	uint32_t first = args->child;

	if (first != NO_NODE && (ast->nodes[first].flags & NODE_FLAG_SELF)) {
		uint32_t slot = (uint32_t)fn_uses_sret(d->ir, args->next_bro);

		if (slot < n) {
			self_slot = slot;
			self_eff = fn->param_effects[slot];
		}
	} else if (ast->nodes[fn->decl].flags & NODE_FLAG_DESTROY) {
		if (n) {
			self_slot = 0;
			self_eff = fn->param_effects[0];
		}
	}
	memset(fn->param_effects, IR_EFFECT_NONE, n);
	if (self_slot != NO_REG) fn->param_effects[self_slot] = self_eff;
}

static void apply_decl_params (Destroyer *d, IRFn *fn, ASTNode *args)
{
	AST *ast = d->ir->ast;
	uint32_t slot = (uint32_t)fn_uses_sret(d->ir, args->next_bro);
	uint32_t last_start = 0;

	for (uint32_t p = args->child; p != NO_NODE; p = ast->nodes[p].next_bro) {
		ASTNode *pn = ast->nodes + p;

		last_start = slot;
		apply_one_param(d, fn, pn, slot);
		uint32_t eight = struct_eightbytes(pn->data_type);

		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
	}
	if (args->flags & NODE_FLAG_VARARG) {
		fn->vararg_effect = args->fx == FX_MARK_CONSUME ? IR_EFFECT_RELEASED
				: (args->fx == FX_MARK_BORROW
					|| decl_syntactic_extern(d->ir, fn) ? IR_EFFECT_NONE
				: IR_EFFECT_ESCAPE);
		fn->has_vararg_effect = 1;
	} else if ((args->flags & NODE_FLAG_VARARG_TYPED) && slot) {
		fn->vararg_effect = fn->param_effects[last_start];
		fn->has_vararg_effect = 1;
	}
}

static uint32_t import_ret_sym (Destroyer *d, const char *name, uint16_t len)
{
	uint32_t fidx = destroy_fn_by_sym(d, name, len);

	if (fidx == NO_REG) return NO_SYMBOL;
	uint32_t decl = d->ir->fns[fidx].decl;

	if (decl == NO_NODE || decl >= d->ir->ast->count) return NO_SYMBOL;
	return d->ir->ast->nodes[decl].sym;
}

static void apply_import_param_rel (IR *ir, IRFn *fn, ImportFx *m)
{
	if (!m->param_rel_count) return;
	ensure_param_releases(ir, fn);
	ensure_param_annot(ir, fn);
	for (uint32_t i = 0; i < m->param_rel_count && i < fn->param_count; i++) {
		if (m->param_releases[i]) fn->param_releases[i] = m->param_releases[i];
		if (m->param_own_fn[i]) fn->param_annot[i] |= IR_PARAM_OWN_FN;
	}
}

static void apply_import_ret_destroy (Destroyer *d, IRFn *fn, ImportFx *m)
{
	if (!m->ret_count) return;
	fn->ret_destroy_syms = arena_alloc(d->ir->arena, sizeof(uint32_t) * m->ret_count);
	for (uint32_t i = 0; i < m->ret_count; i++) {
		fn->ret_destroy_syms[i] = NO_SYMBOL;
		if (!m->ret_present[i]) continue;
		fn->ret_destroy_syms[i] = import_ret_sym(d, m->ret_destroy[i], m->ret_destroy_len[i]);
	}
}

void apply_import_fx (Destroyer *d, IRFn *fn)
{
	if (!fn->sym || !d->sema->import_fx_count) return;
	ImportFx *m = sema_find_import_fx(d->sema, fn->sym, (uint16_t)strlen(fn->sym));

	if (!m) return;
	IR *ir = d->ir;

	if (m->has_fx) {
		uint32_t n = m->effect_count ? m->effect_count : 1;

		fn->param_effects = arena_alloc(ir->arena, n);
		memset(fn->param_effects, IR_EFFECT_NONE, n);
		for (uint32_t i = 0; i < m->effect_count; i++)
			fn->param_effects[i] = m->effects[i];
		fn->effect_count = m->effect_count;
		fn->has_effects = 1;
	}
	if (m->has_vararg) {
		fn->vararg_effect = m->vararg_effect;
		fn->has_vararg_effect = 1;
	}
	if (m->has_ret_alias) {
		fn->ret_alias_valid = 1;
		fn->ret_alias_arg = m->ret_alias;
	}
	if (m->has_ret_effect) {
		fn->ret_effect = m->ret_effect;
		fn->ret_release = m->ret_release;
	}
	apply_import_param_rel(ir, fn, m);
	apply_import_ret_destroy(d, fn, m);
}

void apply_decl_effects (Destroyer *d, IRFn *fn)
{
	IR *ir = d->ir;
	ASTNode *decl = ir->ast->nodes + fn->decl;
	ASTNode *args = ir->ast->nodes + decl->child;
	uint32_t ret_idx = args->next_bro;
	int n = ast_ret_count(ir->ast, ret_idx);

	if (!decl_marked(d, args, ret_idx) && !decl_is_imported(ir, fn->decl))
		return;
	if (!fn->param_effects) {
		fn->effect_count = fn->param_count;
		fn->param_effects = arena_alloc(ir->arena,
				fn->effect_count ? fn->effect_count : 1);
		memset(fn->param_effects, IR_EFFECT_NONE,
				fn->effect_count ? fn->effect_count : 1);
	}
	fn->has_effects = 1;
	reset_imported_effects(d, fn, args);
	apply_decl_params(d, fn, args);
	if (n > 1 && !fn->ret_effects) {
		fn->ret_effects = arena_alloc(ir->arena, n);
		memset(fn->ret_effects, IR_RET_NONE, n);
		fn->ret_releases = arena_alloc(ir->arena, sizeof(char *) * n);
		fn->ret_count = (uint8_t)n;
	}
	for (int i = 0; i < n; i++)
		apply_decl_ret(d, fn, ast_ret_at(ir->ast, ret_idx, i), (uint32_t)i, n);
}

