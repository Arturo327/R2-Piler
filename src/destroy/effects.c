#include "destroy/destroy.h"
#include "destroy/analysis.h"
#include "destroy/effects_internal.h"
#include "ir/internal.h"
#include "sema/common.h"

#include <stdio.h>
#include <stdlib.h>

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

int type_ptr_like (TypeId t)
{
	switch (type_kind(type_repr(t)))
	{
	case TK_PTR: case TK_SLICE: case TK_ARRAY: return 1;
	default: return 0;
	}
}

TypeId fn_first_param (Destroyer *d, IRFn *fn, int *known)
{
	IR *ir = d->ir;

	*known = 0;
	if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) return TYPE_VOID;
	uint32_t args = ir->ast->nodes[fn->decl].child;

	if (args == NO_NODE || ir->ast->nodes[args].child == NO_NODE) return TYPE_VOID;
	*known = 1;
	return ir->ast->nodes[ir->ast->nodes[args].child].data_type;
}

int fn_param_ptr_like (Destroyer *d, IRFn *fn)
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

uint16_t fn_line (Destroyer *d, IRFn *fn)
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

const char *resolve_iface_sym (Destroyer *d, const char *s, uint16_t len, uint16_t line)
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

const char *default_release (IR *ir)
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

typedef struct ScanRes {
	uint32_t *found;
	uint32_t *count;
} ScanRes;

static void scan_module (Destroyer *d, ImportModule *m, const char *name,
		uint16_t len, ScanRes *res)
{
	for (uint16_t i = 0; i < m->item_count; i++) {
		ImportedDecl *it = m->items + i;

		if (it->len != len || memcmp(it->name, name, len)) continue;
		ASTNode *n = d->ir->ast->nodes + it->node;
		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		try_cand(d, it->node, res->found, res->count);
	}
}

static uint16_t resolve_scan_name (Destroyer *d, const char *name, uint16_t len,
		uint32_t *found, uint32_t *count)
{
	uint32_t mod = 0;
	uint16_t sep = 0;
	ScanRes res = { .found = found, .count = count };

	if (imports_qualified_module(d->sema, name, len, &mod, &sep)) {
		scan_module(d, d->sema->modules + mod, name + sep + 2,
				(uint16_t)(len - sep - 2), &res);
		if (!*count) {
			uint32_t origin;

			if (imports_reexport_module(d->sema, d->sema->modules + mod,
					name + sep + 2, (uint16_t)(len - sep - 2), &origin))
				scan_module(d, d->sema->modules + origin,
						name + sep + 2,
						(uint16_t)(len - sep - 2), &res);
		}
	} else {
		scan_local(d, name, len, found, count);
		ImportedDecl *item;
		uint32_t m;

		if (!*count && imports_bound_item(d->sema, name, len, &m, &item))
			scan_module(d, d->sema->modules + m, name, len, &res);
	}
	return sep;
}

const char *resolve_source_name (Destroyer *d, const char *name, uint16_t len,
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

static int fx_less (TypeFx *fx, uint32_t ia, uint32_t ib)
{
	TypeFx *x = fx + ia;
	TypeFx *y = fx + ib;

	if (x->node != y->node) return x->node < y->node;
	if (x->level != y->level) return x->level < y->level;
	return 0;
}

static void fx_sort_range (TypeFx *fx, uint32_t *idx, uint32_t *tmp,
		uint32_t lo, uint32_t hi)
{
	if (hi - lo < 2) return;
	uint32_t mid = lo + (hi - lo) / 2;

	fx_sort_range(fx, idx, tmp, lo, mid);
	fx_sort_range(fx, idx, tmp, mid, hi);
	uint32_t i = lo;
	uint32_t j = mid;
	uint32_t t = lo;

	while (i < mid && j < hi) {
		if (fx_less(fx, idx[j], idx[i])) tmp[t++] = idx[j++];
		else tmp[t++] = idx[i++];
	}
	while (i < mid) tmp[t++] = idx[i++];
	while (j < hi) tmp[t++] = idx[j++];
	for (uint32_t k = lo; k < hi; k++) idx[k] = tmp[k];
}

static void fx_sort (Destroyer *d)
{
	TypeFx *fx = d->ir->type_fx;
	uint32_t n = d->ir->type_fx_count;

	if (n < 2) return;
	uint32_t *idx = arena_alloc(d->ir->arena, sizeof(uint32_t) * n);
	uint32_t *tmp = arena_alloc(d->ir->arena, sizeof(uint32_t) * n);
	TypeFx *sorted = arena_alloc(d->ir->arena, sizeof(TypeFx) * n);

	for (uint32_t i = 0; i < n; i++) idx[i] = i;
	fx_sort_range(fx, idx, tmp, 0, n);
	for (uint32_t i = 0; i < n; i++) sorted[i] = fx[idx[i]];
	memcpy(fx, sorted, sizeof(TypeFx) * n);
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

	if (d->effects_computed) return;
	d->effects_computed = 1;
	if (!d->slim_effects) fx_sort(d);
	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) continue;
		ASTNode *n = ir->ast->nodes + fn->decl;

		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		if (n->type == NODE_FN_DEC && (n->flags & NODE_FLAG_METHOD))
			set_self_effect(d, fn, n);
		if (!d->slim_effects) apply_decl_effects(d, fn);
	}
	if (!d->slim_effects) apply_family_effects(d);
	extern_vararg_defaults(d);
	set_allocator_roles(d);
	resolve_global_releases(d);
	validate_releases(d);
}

int summarizable (Destroyer *d, uint32_t f)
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

int any_param_annotated (Destroyer *d)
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
	if (w->qn && !d->wl_cap_warned) {
		d->wl_cap_warned = 1;
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ 1, 1, 1 },
				"effect summary iteration limit reached;"
				" automatic destruction may be incomplete");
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
	if (any_param_annotated(d)) check_all_contracts(d);
	d->ident_count = 0;
	d->insert_count = 0;
}

