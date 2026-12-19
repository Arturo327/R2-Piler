#include "sema/common.h"
#include "sema/expr_internal.h"
#include "sema/overload.h"

#include <string.h>

typedef struct FnCand {
	uint32_t sym;
	uint32_t decl;
} FnCand;

typedef struct CandList {
	FnCand *items;
	uint32_t count;
	uint32_t cap;
} CandList;

typedef struct FnParams {
	uint32_t count;
	uint32_t fixed;
	uint32_t *nodes;
	int typed_vararg;
	int c_vararg;
	int implicit_self;
} FnParams;

typedef struct CallArg {
	uint32_t arg;
	uint32_t expr;
	const char *name;
	uint16_t name_len;
	TypeId type;
	int named;
	int spread;
	int deferred;
} CallArg;

typedef struct CallShape {
	CallArg *args;
	uint32_t count;
} CallShape;

typedef struct ArgMap {
	uint32_t param;
	int extra;
} ArgMap;

typedef struct MapResult {
	uint32_t cost;
	uint32_t defaults;
	int variadic;
} MapResult;

typedef struct MapView {
	const CallShape *sh;
	const FnParams *p;
	const ArgMap *map;
} MapView;

typedef struct CandPick {
	uint32_t sym;
	uint32_t decl;
	uint32_t cost;
	uint32_t defaults;
	int pref;
	int variadic;
	const ArgMap *map;
} CandPick;

typedef struct MapCtx {
	Sema *s;
	const FnParams *p;
	const CallShape *sh;
	ArgMap *map;
	uint8_t *claimed;
	uint32_t pos;
	uint32_t cost;
	uint32_t defaults;
	int variadic;
} MapCtx;

int fn_overloadable (Sema *s, uint32_t decl)
{
	ASTNode *n = s->ast->nodes + decl;

	if (n->type != NODE_FN_DEC) return 0;
	if (n->flags & NODE_FLAG_EXPORT) return 0;
	if (!(n->flags & NODE_FLAG_METHOD) && n->len == 4
			&& memcmp(n->str, "main", 4) == 0) return 0;
	return 1;
}

int fn_signatures_equal (Sema *s, uint32_t a, uint32_t b)
{
	ASTNode *fa = s->ast->nodes + a;
	ASTNode *fb = s->ast->nodes + b;
	uint32_t pa = s->ast->nodes[fa->child].child;
	uint32_t pb = s->ast->nodes[fb->child].child;
	uint16_t vf = NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED;

	if ((s->ast->nodes[fa->child].flags & vf)
			!= (s->ast->nodes[fb->child].flags & vf))
		return 0;
	while (pa != NO_NODE && pb != NO_NODE) {
		ASTNode *x = s->ast->nodes + pa;
		ASTNode *y = s->ast->nodes + pb;
		int rx = (x->flags & NODE_FLAG_REF_LOWERED) != 0;
		int ry = (y->flags & NODE_FLAG_REF_LOWERED) != 0;

		if (rx != ry) return 0;
		if (type_unconst_of(x->data_type) != type_unconst_of(y->data_type))
			return 0;
		pa = x->next_bro;
		pb = y->next_bro;
	}
	return pa == NO_NODE && pb == NO_NODE;
}

static void cand_push (CandList *l, Sema *s, uint32_t sym)
{
	Symbol *sy = &s->table.symbols[sym];

	if (sy->kind != SYMBOL_FN || sy->decl == NO_NODE) return;
	if (l->count == l->cap) {
		uint32_t cap = l->cap ? l->cap << 1 : 8;

		l->items = arena_realloc(s->arena, l->items, sizeof(FnCand) * l->cap,
				sizeof(FnCand) * cap);
		l->cap = cap;
	}
	l->items[l->count].sym = sym;
	l->items[l->count].decl = sy->decl;
	l->count++;
}

static void collect_module_cands (Sema *s, uint32_t mod, const char *name, uint16_t len, CandList *l)
{
	ImportModule *m = s->modules + mod;
	uint32_t before = l->count;

	for (uint32_t i = 0; i < m->item_count; i++) {
		ImportedDecl *it = m->items + i;
		ASTNode *n;

		if (it->len != len || memcmp(it->name, name, len) != 0) continue;
		n = s->ast->nodes + it->node;
		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		cand_push(l, s, n->sym);
	}
	if (l->count == before) {
		for (uint32_t e = 0; e < m->reexport_count; e++) {
			Reexport *re = m->reexports + e;

			if (re->len != len || memcmp(re->name, name, len)) continue;
			for (uint32_t o = 0; o < s->module_count; o++) {
				ImportModule *om = s->modules + o;

				if (om->name_len == re->origin_len
						&& !memcmp(om->name, re->origin, om->name_len))
					collect_module_cands(s, o, name, len, l);
			}
		}
	}
}

static int cand_shadows (Sema *s, const CandList *l, uint32_t decl)
{
	for (uint32_t i = 0; i < l->count; i++)
		if (class_method_sig_equal(s, l->items[i].decl, decl)) return 1;
	return 0;
}

static void collect_class_cands (Sema *s, TypeId cls, const char *name, uint16_t len, CandList *l)
{
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) return;
		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;

			if (fn->type != NODE_FN_DEC || !(fn->flags & NODE_FLAG_METHOD)) continue;
			if (fn->op != OP_NONE || fn->sym == NO_SYMBOL) continue;
			if (fn->len != len || memcmp(fn->str, name, len)) continue;
			if (cand_shadows(s, l, m)) continue;
			cand_push(l, s, fn->sym);
		}
		cls = class_parent_of(cls);
	}
}

static uint16_t last_qualifier (const char *name, uint16_t len)
{
	uint16_t at = 0;

	for (uint16_t i = 0; i + 1 < len; i++)
		if (name[i] == ':' && name[i + 1] == ':') at = i;
	return at;
}

static int collect_qualified (Sema *s, ASTNode *n, CandList *l)
{
	uint32_t mod;
	uint16_t sep;

	if (imports_qualified_module(s, n->str, n->len, &mod, &sep)) {
		collect_module_cands(s, mod, n->str + sep + 2, n->len - sep - 2, l);
		return 1;
	}
	sep = last_qualifier(n->str, n->len);
	if (!sep || sep + 2 >= n->len) return 0;
	TypeId cls = type_canon(sema_lookup_type(s, n->str, sep, 0));

	if (type_kind(cls) == TK_CLASS) {
		collect_class_cands(s, cls, n->str + sep + 2, n->len - sep - 2, l);
		return 1;
	}
	return 0;
}

static void collect_unqualified (Sema *s, ASTNode *n, CandList *l)
{
	uint32_t local = symtab_find(&s->table, n->str, n->len);

	if (local != NO_SYMBOL && s->table.symbols[local].depth > 0) {
		cand_push(l, s, local);
		return;
	}
	if (s->curr_class != TYPE_ERROR) {
		collect_class_cands(s, s->curr_class, n->str, n->len, l);
		if (l->count) return;
	}

	uint32_t at = NO_SYMBOL;

	while ((at = symtab_find_at(&s->table, n->str, n->len, 0, at)) != NO_SYMBOL)
		cand_push(l, s, at);
	if (l->count) return;
	for (uint32_t i = 0; i < s->binding_count; i++) {
		ImportBinding *b = s->bindings + i;

		if (b->len == n->len && !memcmp(b->name, n->str, n->len))
			collect_module_cands(s, b->module, b->item->name, b->item->len, l);
	}
}

static void collect_fn_cands (Sema *s, ASTNode *n, CandList *l)
{
	if (last_qualifier(n->str, n->len)) {
		if (collect_qualified(s, n, l)) return;
		return;
	}
	collect_unqualified(s, n, l);
}

static void load_fn_params (Sema *s, uint32_t decl, FnParams *p)
{
	ASTNode *fn = s->ast->nodes + decl;
	ASTNode *args = s->ast->nodes + fn->child;
	uint32_t param = args->child;
	uint16_t flags = args->flags;

	p->count = 0;
	for (uint32_t q = param; q != NO_NODE; q = s->ast->nodes[q].next_bro)
		p->count++;
	p->nodes = arena_alloc(s->arena, sizeof(uint32_t) * (p->count + 1u));
	for (uint32_t i = 0; param != NO_NODE; i++) {
		p->nodes[i] = param;
		param = s->ast->nodes[param].next_bro;
	}
	p->typed_vararg = (flags & NODE_FLAG_VARARG_TYPED) != 0;
	p->c_vararg = (flags & NODE_FLAG_VARARG) != 0;
	p->implicit_self = 0;
	p->fixed = p->typed_vararg && p->count ? p->count - 1 : p->count;
}

static uint32_t param_named (Sema *s, const FnParams *p, const char *name, uint16_t len)
{
	for (uint32_t i = 0; i < p->count; i++) {
		ASTNode *n = s->ast->nodes + p->nodes[i];

		if (n->len == len && memcmp(n->str, name, len) == 0) return i;
	}
	return NO_NODE;
}

static int untyped_target_ok (TypeId target)
{
	TypeKind kind = type_kind(target);

	return types[target].size && kind != TK_PTR
			&& type_ptr_repr(target) == TYPE_ERROR
			&& kind != TK_NULL && kind != TK_STR && kind != TK_VOID
			&& kind != TK_STRUCT && kind != TK_CLASS
			&& kind != TK_ARRAY && kind != TK_SLICE;
}

static int lit_fits_param (Sema *s, uint32_t node, TypeId target)
{
	const Type *t = types + type_canon(type_unconst_of(target));
	unsigned width = t->size * 8u;
	uint64_t bits;

	if (t->kind == TK_FLOAT) return 1;
	if (!width || width > 64) return 0;
	if (!lit_node_bits(s, s->ast->nodes + node, &bits)) return 0;
	TypeId src = s->ast->nodes[node].data_type;
	if (src == TYPE_UNTYPED_UINT)
		return !t->sign || bits <= (width == 64 ? (uint64_t)INT64_MAX
				: (((uint64_t)1 << (width - 1)) - 1));
	int64_t v = (int64_t)bits;
	if (!t->sign) {
		if (v < 0) return 0;
		if (width == 64) return 1;
		return (uint64_t)v <= (((uint64_t)1 << width) - 1);
	}
	int64_t max = width == 64 ? INT64_MAX
			: (int64_t)(((uint64_t)1 << (width - 1)) - 1);
	int64_t min = width == 64 ? INT64_MIN
			: -(int64_t)((uint64_t)1 << (width - 1));
	return v >= min && v <= max;
}

static int arg_score (Sema *s, uint32_t node, TypeId arg, TypeId param)
{
	if (arg == TYPE_ERROR || param == TYPE_ERROR) return 2;
	if (type_kind(arg) == TK_UNTYPED_INT) {
		TypeId def = arg == TYPE_UNTYPED_UINT ? TYPE_u64
				: arg == TYPE_UNTYPED_CHAR ? TYPE_i8 : TYPE_i64;
		TypeId pt = type_canon(type_unconst_of(param));

		if (pt == def) return 0;
		if (untyped_target_ok(pt) && lit_fits_param(s, node, pt))
			return type_is_float(pt) ? 2 : 1;
		return -1;
	}
	if (s->ast->nodes[node].type == NODE_LIT_FLOAT) {
		TypeId pt = type_canon(type_unconst_of(param));

		if (type_is_float(pt))
			return type_unconst_of(arg) == pt ? 0 : 1;
		return -1;
	}
	if (type_unconst_of(arg) == type_unconst_of(param)) return 0;
	if (sema_array_slice_compat(arg, param)) return 2;
	if (sema_implicit_cast_ok(arg, param)) return 2;
	return -1;
}

static int ref_arg_score (Sema *s, const CallArg *a, TypeId want)
{
	ASTNode *n = s->ast->nodes + a->expr;
	uint8_t kind = n->type;

	if (kind != NODE_ID && kind != NODE_DEREF && kind != NODE_INDEX
			&& kind != NODE_DOT) return -1;
	if (kind == NODE_ID && n->sym != NO_SYMBOL
			&& s->table.symbols[n->sym].kind == SYMBOL_FN) return -1;
	if (a->type == TYPE_ERROR || want == TYPE_ERROR) return 0;
	TypeId ptr = type_ptr_to(a->type);
	if (ptr == TYPE_ERROR) return -1;
	return sema_ref_types_match(ptr, want) ? 0 : -1;
}

static int deferred_score (Sema *s, const CallArg *a, TypeId want)
{
	CandList l = {0};
	TypeId canon = type_canon(type_unconst_of(want));
	uint32_t hits = 0;

	if (type_kind(canon) != TK_PTR || type_kind(types[canon].base) != TK_FN)
		return -1;
	collect_fn_cands(s, s->ast->nodes + a->expr, &l);
	for (uint32_t i = 0; i < l.count; i++) {
		TypeId ft = s->table.symbols[l.items[i].sym].fn_type;

		if (ft != TYPE_ERROR && (ft == want || type_canon(ft) == canon)) hits++;
	}
	return hits == 1 ? 0 : -1;
}

static int arg_param_score (Sema *s, const CallArg *a, ASTNode *param)
{
	if (param->flags & NODE_FLAG_REF_LOWERED) {
		if (a->deferred) return -1;
		return ref_arg_score(s, a, param->data_type);
	}
	if (a->deferred) return deferred_score(s, a, param->data_type);
	return arg_score(s, a->expr, a->type, param->data_type);
}

static int typed_extra_score (Sema *s, const CallArg *a, const FnParams *p)
{
	TypeId slice = s->ast->nodes[p->nodes[p->count - 1]].data_type;
	TypeId elem = types[slice].base;

	if (a->deferred) return deferred_score(s, a, elem);
	return arg_score(s, a->expr, a->type, elem);
}

static int spread_score (Sema *s, const CallArg *a, const FnParams *p)
{
	TypeId slice = s->ast->nodes[p->nodes[p->count - 1]].data_type;

	if (a->deferred || a->type == TYPE_ERROR) return -1;
	if (a->type == slice) return 0;
	return sema_array_slice_compat(a->type, slice) ? 2 : -1;
}

static int map_named (MapCtx *m, const CallArg *a, uint32_t i)
{
	if (m->p->typed_vararg || m->p->c_vararg) return 0;
	uint32_t pi = param_named(m->s, m->p, a->name, a->name_len);
	if (pi == NO_NODE || m->claimed[pi]) return 0;
	m->claimed[pi] = 1;
	m->map[i].param = pi;
	int score = arg_param_score(m->s, a, m->s->ast->nodes + m->p->nodes[pi]);
	if (score < 0) return 0;
	m->cost += (uint32_t)score;
	return 1;
}

static int map_spread (MapCtx *m, const CallArg *a, uint32_t i)
{
	if (!m->p->typed_vararg || i + 1 != m->sh->count) return 0;
	int score = spread_score(m->s, a, m->p);
	if (score < 0) return 0;
	m->cost += (uint32_t)score;
	m->variadic = 1;
	m->map[i].extra = 1;
	return 1;
}

static int map_positional (MapCtx *m, const CallArg *a, uint32_t i)
{
	if (m->pos < m->p->fixed) {
		uint32_t pi = m->pos++;

		if (m->claimed[pi]) return 0;
		m->claimed[pi] = 1;
		m->map[i].param = pi;
		int score = arg_param_score(m->s, a, m->s->ast->nodes + m->p->nodes[pi]);
		if (score < 0) return 0;
		m->cost += (uint32_t)score;
		return 1;
	}
	if (m->p->c_vararg) return 1;
	if (!m->p->typed_vararg) return 0;
	int score = typed_extra_score(m->s, a, m->p);
	if (score < 0) return 0;
	m->cost += (uint32_t)score;
	m->variadic = 1;
	m->map[i].extra = 1;
	return 1;
}

static int map_arg (MapCtx *m, uint32_t i)
{
	const CallArg *a = &m->sh->args[i];

	if (a->spread) return map_spread(m, a, i);
	if (a->named) return map_named(m, a, i);
	return map_positional(m, a, i);
}

static int map_candidate (Sema *s, const FnParams *p, const CallShape *sh, ArgMap *map, MapResult *res)
{
	MapCtx m = { s, p, sh, map, NULL, 0, 0, 0, 0 };

	m.claimed = arena_alloc(s->arena, p->count ? p->count : 1);
	memset(m.claimed, 0, p->count);
	if (p->implicit_self) {
		if (!p->count) return 0;
		m.claimed[0] = 1;
		m.pos = 1;
	}
	for (uint32_t i = 0; i < sh->count; i++)
		if (!map_arg(&m, i)) return 0;
	for (uint32_t i = 0; i < p->fixed; i++) {
		if (m.claimed[i]) continue;
		if (s->ast->nodes[p->nodes[i]].child != NO_NODE) { m.defaults++; continue; }
		return 0;
	}
	res->cost = m.cost;
	res->defaults = m.defaults;
	res->variadic = m.variadic;
	return 1;
}

static void count_call_args (Sema *s, uint32_t call, CallShape *sh)
{
	uint32_t count = 0;
	uint32_t a = s->ast->nodes[call].child;

	for (; a != NO_NODE; a = s->ast->nodes[a].next_bro) count++;
	sh->count = count;
	sh->args = arena_alloc(s->arena, sizeof(CallArg) * (count + 1u));
	memset(sh->args, 0, sizeof(CallArg) * (count + 1u));
	a = s->ast->nodes[call].child;
	for (uint32_t i = 0; a != NO_NODE; i++) {
		sh->args[i].arg = a;
		a = s->ast->nodes[a].next_bro;
	}
}

int sema_fn_name_overloaded (Sema *s, uint32_t idx)
{
	CandList l = {0};
	ASTNode *n = s->ast->nodes + idx;

	if (n->type != NODE_ID) return 0;
	collect_fn_cands(s, n, &l);
	return l.count > 1;
}

static void shape_fill (Sema *s, uint32_t call, CallShape *sh)
{
	count_call_args(s, call, sh);
	for (uint32_t i = 0; i < sh->count; i++) {
		CallArg *ca = &sh->args[i];
		ASTNode *an = s->ast->nodes + ca->arg;

		ca->expr = ca->arg;
		if (an->type == NODE_NAMED_ARG) {
			ca->named = 1;
			ca->name = an->str;
			ca->name_len = an->len;
			ca->expr = an->child;
		}
		if (ca->expr != NO_NODE && s->ast->nodes[ca->expr].type == NODE_SPREAD) {
			ca->spread = 1;
			ca->expr = s->ast->nodes[ca->expr].child;
		}
		if (ca->expr != NO_NODE && sema_fn_name_overloaded(s, ca->expr))
			ca->deferred = 1;
		else ca->type = ca->expr == NO_NODE ? TYPE_ERROR : check_expr(s, ca->expr);
	}
}

static int tuple_better (const CandPick *a, const CandPick *b)
{
	if (a->cost != b->cost) return a->cost < b->cost;
	if (a->defaults != b->defaults) return a->defaults < b->defaults;
	if (a->pref != b->pref) return a->pref < b->pref;
	return a->variadic < b->variadic;
}

static int pick_candidate (Sema *s, const CandList *cands, const CallShape *sh,
		CandPick *best)
{
	int found = 0;
	uint32_t ties = 0;

	for (uint32_t i = 0; i < cands->count; i++) {
		FnParams p;

		load_fn_params(s, cands->items[i].decl, &p);
		ArgMap *map = arena_alloc(s->arena, sizeof(ArgMap) * (sh->count + 1u));

		memset(map, 0, sizeof(ArgMap) * (sh->count + 1u));
		MapResult res;

		if (!map_candidate(s, &p, sh, map, &res)) continue;
		CandPick cur = { cands->items[i].sym, cands->items[i].decl,
				res.cost, res.defaults, 0, res.variadic, map };

		if (!found || tuple_better(&cur, best)) {
			*best = cur;
			found = 1;
			ties = 1;
		} else if (cur.cost == best->cost && cur.defaults == best->defaults
				&& cur.pref == best->pref && cur.variadic == best->variadic)
			ties++;
	}
	if (!found) return 0;
	return ties == 1 ? 1 : 2;
}

static PreArg *build_pre_table (Sema *s, const CallShape *sh, uint32_t *count, uint32_t *cap)
{
	PreArg *table = arena_alloc(s->arena, sizeof(PreArg) * (sh->count + 2u));

	*count = 0;
	*cap = sh->count + 2u;
	for (uint32_t i = 0; i < sh->count; i++) {
		const CallArg *a = &sh->args[i];

		if (a->deferred || a->expr == NO_NODE) continue;
		table[*count].node = a->expr;
		table[*count].type = a->type;
		(*count)++;
	}
	return table;
}

static uint32_t pick_fn_value (Sema *s, const CandList *l, TypeId want, uint32_t *hits)
{
	uint32_t hit = NO_SYMBOL;

	*hits = 0;
	for (uint32_t i = 0; i < l->count; i++) {
		TypeId ft = s->table.symbols[l->items[i].sym].fn_type;

		if (want != TYPE_ERROR && ft != TYPE_ERROR
				&& (ft == want || type_canon(ft) == type_canon(want))) {
			hit = l->items[i].sym;
			(*hits)++;
		}
	}
	return hit;
}

static void report_fn_value_error (Sema *s, ASTNode *n, TypeId want, uint32_t hits)
{
	if (want == TYPE_ERROR || type_kind(want) != TK_PTR
			|| type_kind(types[want].base) != TK_FN)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"overloaded function '%.*s' cannot be used here without"
				" an explicit function-pointer type", (int)n->len, n->str);
	else if (hits > 1)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"ambiguous overloaded function '%.*s' for type %s",
				(int)n->len, n->str, types[want].name);
	else error_report(s->err, ERR_ERROR, node_loc(n),
			"no overload of '%.*s' matches type %s",
			(int)n->len, n->str, types[want].name);
}

int sema_fn_value_expected (Sema *s, uint32_t idx, TypeId want)
{
	CandList l = {0};
	ASTNode *n = s->ast->nodes + idx;

	if (n->type != NODE_ID) return 0;
	collect_fn_cands(s, n, &l);
	if (!l.count) return 0;
	uint32_t hits;
	uint32_t hit = pick_fn_value(s, &l, want, &hits);
	if (hits == 1) {
		ASTNode *decl = s->ast->nodes + s->table.symbols[hit].decl;

		if (decl->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)) {
			error_report(s->err, ERR_ERROR, node_loc(n),
					"the %s of class '%s' cannot be used as a value",
					decl->flags & NODE_FLAG_INIT ? "initializer" : "destructor",
					types[s->table.symbols[hit].owner].name);
			n->data_type = TYPE_ERROR;
			return 0;
		}
		check_method_visibility(s, hit, idx);
		n->sym = hit;
		n->data_type = s->table.symbols[hit].fn_type;
		return 1;
	}
	report_fn_value_error(s, n, want, hits);
	n->data_type = TYPE_ERROR;
	return 0;
}

static void resolve_deferred (Sema *s, const MapView *view, PreArg *table, uint32_t *count)
{
	for (uint32_t i = 0; i < view->sh->count; i++) {
		const CallArg *a = &view->sh->args[i];
		TypeId want = TYPE_ERROR;

		if (!a->deferred) continue;
		if (view->map[i].param != NO_NODE) {
			ASTNode *pn = s->ast->nodes + view->p->nodes[view->map[i].param];

			if (!(pn->flags & NODE_FLAG_REF_LOWERED)) want = pn->data_type;
		} else if (view->map[i].extra && view->p->typed_vararg) {
			TypeId slice = s->ast->nodes[view->p->nodes[view->p->count - 1]]
					.data_type;

			want = types[slice].base;
		}
		sema_fn_value_expected(s, a->expr, want);
		table[*count].node = a->expr;
		table[*count].type = s->ast->nodes[a->expr].data_type;
		(*count)++;
	}
}

static void install_pre_args (Sema *s, const CallShape *sh, const CandPick *pick)
{
	FnParams p;

	load_fn_params(s, pick->decl, &p);
	uint32_t cap;
	MapView view = { sh, &p, pick->map };

	s->pre_args = build_pre_table(s, sh, &s->pre_count, &cap);
	s->pre_cap = cap;
	resolve_deferred(s, &view, s->pre_args, &s->pre_count);
}

void sema_pre_args_clear (Sema *s)
{
	s->pre_args = NULL;
	s->pre_count = 0;
	s->pre_cap = 0;
}

int sema_pre_arg_add (Sema *s, uint32_t node, TypeId type)
{
	if (s->pre_count >= s->pre_cap) return 0;
	s->pre_args[s->pre_count].node = node;
	s->pre_args[s->pre_count].type = type;
	s->pre_count++;
	return 1;
}

static void accept_pick (Sema *s, uint32_t idx, const CandPick *pick, const CallShape *sh)
{
	ASTNode *n = s->ast->nodes + idx;

	n->sym = pick->sym;
	if (pick->sym != s->curr_fn) s->table.symbols[pick->sym].read = 1;
	check_method_visibility(s, pick->sym, idx);
	install_pre_args(s, sh, pick);
	check_call_args(s, idx, pick->decl);
	sema_pre_args_clear(s);
	s->ast->nodes[idx].data_type = type_unconst_of(s->table.symbols[pick->sym].type);
}

static int pick_method_candidate (Sema *s, const CandList *cands,
		const CallShape *sh, int dot_form, CandPick *best)
{
	int found = 0;
	uint32_t ties = 0;

	for (uint32_t i = 0; i < cands->count; i++) {
		int self = class_fn_has_self(s, cands->items[i].decl) != 0;
		int pref = (dot_form ? !self : self) ? 1 : 0;
		FnParams p;

		load_fn_params(s, cands->items[i].decl, &p);
		p.implicit_self = dot_form && self;
		ArgMap *map = arena_alloc(s->arena, sizeof(ArgMap) * (sh->count + 2u));

		memset(map, 0, sizeof(ArgMap) * (sh->count + 2u));
		MapResult res;

		if (!map_candidate(s, &p, sh, map, &res)) continue;
		CandPick cur = { cands->items[i].sym, cands->items[i].decl,
				res.cost, res.defaults, pref, res.variadic, map };

		if (!found || tuple_better(&cur, best)) {
			*best = cur;
			found = 1;
			ties = 1;
		} else if (cur.cost == best->cost && cur.defaults == best->defaults
				&& cur.pref == best->pref && cur.variadic == best->variadic)
			ties++;
	}
	if (!found) return 0;
	return ties == 1 ? 1 : 2;
}

int sema_resolve_method (Sema *s, uint32_t idx, const MethodRef *ref, uint32_t *chosen)
{
	CandList cands = {0};
	ASTNode *n = s->ast->nodes + idx;

	collect_class_cands(s, ref->cls, ref->name, ref->len, &cands);
	if (cands.count <= 1) return 0;
	CallShape sh;

	shape_fill(s, idx, &sh);
	CandPick pick;
	int kind = pick_method_candidate(s, &cands, &sh, ref->dot_form, &pick);

	if (kind == 0) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"no overload of '%.*s' matches the arguments",
				(int)ref->len, ref->name);
		n->data_type = TYPE_ERROR;
		return 2;
	}
	if (kind == 2) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"ambiguous call to overloaded '%.*s'",
				(int)ref->len, ref->name);
		n->data_type = TYPE_ERROR;
		return 2;
	}
	*chosen = pick.decl;
	install_pre_args(s, &sh, &pick);
	n->sym = pick.sym;
	return 1;
}

int sema_resolve_call (Sema *s, uint32_t idx)
{
	CandList cands = {0};
	ASTNode *n = s->ast->nodes + idx;

	collect_fn_cands(s, n, &cands);
	if (cands.count <= 1) return 0;
	CallShape sh;

	shape_fill(s, idx, &sh);
	CandPick pick;
	int kind = pick_candidate(s, &cands, &sh, &pick);
	if (kind == 0) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"no overload of '%.*s' matches the arguments",
				(int)n->len, n->str);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	if (kind == 2) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"ambiguous call to overloaded '%.*s'", (int)n->len, n->str);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	accept_pick(s, idx, &pick, &sh);
	return 1;
}

int sema_pre_arg_type (Sema *s, uint32_t node, TypeId *out)
{
	for (uint32_t i = 0; i < s->pre_count; i++)
		if (s->pre_args[i].node == node) {
			*out = s->pre_args[i].type;
			return 1;
		}
	return 0;
}

static void collect_class_ops (Sema *s, TypeId cls, uint8_t op, CandList *l)
{
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) return;
		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;

			if (fn->type != NODE_FN_DEC || fn->op != op) continue;
			if (fn->sym == NO_SYMBOL) continue;
			if (cand_shadows(s, l, m)) continue;
			cand_push(l, s, fn->sym);
		}
		cls = class_parent_of(cls);
	}
}

static int class_has_own_init (Sema *s, TypeId cls)
{
	uint32_t decl = class_decl_node(s, cls);

	if (decl == NO_NODE) return 0;
	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_INIT)
				&& fn->sym != NO_SYMBOL) return 1;
	}
	return 0;
}

static void collect_class_inits (Sema *s, TypeId cls, CandList *l)
{
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) return;
		int own = class_has_own_init(s, cls);

		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;

			if (fn->type != NODE_FN_DEC || !(fn->flags & NODE_FLAG_INIT)) continue;
			if (fn->sym == NO_SYMBOL) continue;
			cand_push(l, s, fn->sym);
		}
		if (own) return;
		cls = class_parent_of(cls);
	}
}

static void shape_alloc (Sema *s, CallShape *sh, uint32_t count)
{
	sh->count = count;
	sh->args = arena_alloc(s->arena, sizeof(CallArg) * (count + 1u));
	memset(sh->args, 0, sizeof(CallArg) * (count + 1u));
}

static void shape_fill_types (Sema *s, const uint32_t *nodes, uint32_t count, CallShape *sh)
{
	for (uint32_t i = 0; i < count; i++) {
		sh->args[i].arg = nodes[i];
		sh->args[i].expr = nodes[i];
		sh->args[i].type = s->ast->nodes[nodes[i]].data_type;
	}
}

static void shape_fill_nodes (Sema *s, const uint32_t *nodes, uint32_t count,
		CallShape *sh)
{
	for (uint32_t i = 0; i < count; i++) {
		sh->args[i].arg = nodes[i];
		sh->args[i].expr = nodes[i];
		if (sema_fn_name_overloaded(s, nodes[i])) sh->args[i].deferred = 1;
		else sh->args[i].type = check_expr(s, nodes[i]);
	}
}

int sema_resolve_op (Sema *s, TypeId cls, uint8_t op, const uint32_t *args,
		uint32_t count, int checked, uint32_t *chosen)
{
	CandList cands = {0};
	CallShape sh;
	CandPick pick;

	collect_class_ops(s, cls, op, &cands);
	if (cands.count <= 1) return 0;
	shape_alloc(s, &sh, count);
	if (checked) shape_fill_types(s, args, count, &sh);
	else shape_fill_nodes(s, args, count, &sh);
	int kind = pick_method_candidate(s, &cands, &sh, 1, &pick);

	if (kind == 0) return 2;
	if (kind == 2) return 3;
	*chosen = pick.decl;
	install_pre_args(s, &sh, &pick);
	return 1;
}

int sema_resolve_init (Sema *s, uint32_t idx, TypeId cls, uint32_t *chosen)
{
	CandList cands = {0};
	CallShape sh;
	CandPick pick;

	collect_class_inits(s, cls, &cands);
	if (cands.count <= 1) return 0;
	shape_fill(s, idx, &sh);
	int kind = pick_method_candidate(s, &cands, &sh, 1, &pick);

	if (kind == 0) return 2;
	if (kind == 2) return 3;
	*chosen = pick.decl;
	install_pre_args(s, &sh, &pick);
	return 1;
}

void sema_report_op_overload (Sema *s, uint32_t idx, uint8_t op, int kind)
{
	if (kind == 2)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"no overload of operator '%s' matches the arguments",
				op_spelling(op));
	else error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"ambiguous call to overloaded operator '%s'", op_spelling(op));
}

void sema_report_init_overload (Sema *s, uint32_t idx, TypeId cls, int kind)
{
	if (kind == 2)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"no overload of the initializer of class '%s' matches"
				" the arguments", types[cls].name);
	else error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"ambiguous call to the overloaded initializer of class '%s'",
			types[cls].name);
}
