#include "sema/common.h"
#include "sema/expr_internal.h"
#include "sema/tmpl.h"
#include "sema/overload.h"

#include <stdarg.h>
#include <stdio.h>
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

typedef TmplArg CallArg;
typedef TmplShape CallShape;

typedef struct ArgMap {
	uint32_t param;
	int extra;
} ArgMap;

typedef struct MapResult {
	uint32_t cost;
	uint32_t defaults;
	int variadic;
} MapResult;

typedef struct MapFailure {
	int kind;
	int ref;
	uint32_t arg;
	TypeId got;
	TypeId want;
	const char *name;
	uint16_t name_len;
} MapFailure;

enum {
	MAP_FAIL_NONE = 0,
	MAP_FAIL_ARITY,
	MAP_FAIL_NAMED,
	MAP_FAIL_DUP,
	MAP_FAIL_SPREAD,
	MAP_FAIL_ARG
};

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

typedef struct TmplEval {
	uint32_t decl;
	uint32_t preview;
	TypeId *args;
	uint16_t nargs;
	uint8_t shape_fail;
	TmplWhy why;
	CandPick pick;
} TmplEval;

static int tmpl_eval_candidate (Sema *s, uint32_t tdecl, const CallShape *sh, const TypeId *exp, uint16_t exp_count, int dot_form, TmplEval *ev, int *missing);
static void install_pre_args (Sema *s, const CallShape *sh, const CandPick *pick);
static uint32_t tmpl_collect (Sema *s, const CandList *all, uint32_t *tdecls);
static void tmpl_collect_concrete (Sema *s, const CandList *all, CandList *out);
static inline void tmpl_report_constraint_fail (Sema *s, TmplEval *ev, uint32_t idx);
static void tmpl_report_infer_fail (Sema *s, uint32_t tdecl, int missing, uint32_t idx);
static int tmpl_score_decl (Sema *s, uint32_t decl, const CallShape *sh, int dot_form, CandPick *pick);
static void tmpl_report_shape_error (Sema *s, TmplEval *ev, uint32_t idx, const char *name, uint16_t len);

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
	MapFailure *fail;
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
	if (is_tmpl_decl(s, a) || is_tmpl_decl(s, b)) {
		if (!is_tmpl_decl(s, a) || !is_tmpl_decl(s, b)) return 0;
		return tmpl_decls_equal(s, a, b);
	}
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
	if (sy->is_instance) return;
	if (l->count == l->cap) {
		uint32_t cap = l->cap ? l->cap << 1 : 8;

		l->items = arena_realloc(s->arena, l->items, sizeof(FnCand) * l->cap, sizeof(FnCand) * cap);
		l->cap = cap;
	}
	l->items[l->count].sym = sym;
	l->items[l->count].decl = sy->decl;
	l->count++;
}

static void collect_module_cands_ex (Sema *s, uint32_t mod, const char *name, uint32_t len, CandList *l, int include_hidden)
{
	ImportModule *m = s->modules + mod;

	for (uint32_t i = 0; i < m->item_count; i++) {
		ImportedDecl *it = m->items + i;
		ASTNode *n;

		if (it->len != len || memcmp(it->name, name, len) != 0) continue;
		if (it->hidden && !include_hidden) continue;
		n = s->ast->nodes + it->node;
		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		cand_push(l, s, n->sym);
	}
}

static uint16_t last_qualifier (const char *name, uint16_t len);
static void collect_module_cands (Sema *s, uint32_t mod, const char *name, uint16_t len, CandList *l);

static uint32_t origin_alias_target (Sema *s, ImportModule *om, const char *alias, uint16_t alen)
{
	for (uint16_t i = 0; i < om->alias_reexport_count; i++) {
		Reexport *e = om->alias_reexports + i;

		if (e->len != alen || memcmp(e->name, alias, alen)) continue;
		for (uint32_t o = 0; o < s->module_count; o++) {
			ImportModule *mod = s->modules + o;

			if (mod->name_len == e->origin_len
					&& memcmp(mod->name, e->origin, e->origin_len) == 0)
				return o;
		}
	}
	return NO_MODULE_ID;
}

static void collect_origin_cands (Sema *s, const char *name, uint16_t len, CandList *l)
{
	if (s->tmpl_origin_mod == NO_MODULE_ID) return;
	collect_module_cands_ex(s, s->tmpl_origin_mod, name, len, l, 1);
	if (l->count) return;
	ImportModule *m = s->modules + s->tmpl_origin_mod;
	uint16_t sep = last_qualifier(name, len);

	if (sep) {
		uint32_t target = origin_alias_target(s, m, name, sep);

		if (target != NO_MODULE_ID) {
			const char *base = name + sep + 2;

			collect_module_cands(s, target, base, (uint16_t)(len - sep - 2), l);
			if (l->count) return;
		}
	}

	for (uint32_t e = 0; e < m->reexport_count; e++) {
		Reexport *re = m->reexports + e;

		if (re->len != len || memcmp(re->name, name, len)) continue;
		for (uint32_t o = 0; o < s->module_count; o++) {
			ImportModule *om = s->modules + o;

			if (om->name_len == re->origin_len
					&& !memcmp(om->name, re->origin, om->name_len))
				collect_module_cands_ex(s, o, name, len, l, 0);
		}
	}
}

static void collect_module_cands (Sema *s, uint32_t mod, const char *name, uint16_t len, CandList *l)
{
	ImportModule *m = s->modules + mod;
	uint32_t before = l->count;

	collect_module_cands_ex(s, mod, name, len, l, 0);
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
	uint32_t local = sema_find_symbol(s, n->str, n->len);

	if (local != NO_SYMBOL && s->table.symbols[local].depth > 0) {
		cand_push(l, s, local);
		return;
	}
	if (s->curr_class != TYPE_ERROR) {
		collect_class_cands(s, s->curr_class, n->str, n->len, l);
		if (l->count) return;
	}
	if (s->tmpl_origin_mod != NO_MODULE_ID) {
		collect_origin_cands(s, n->str, n->len, l);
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

static int map_fail_arg (MapCtx *m, const CallArg *a, uint32_t i, TypeId want, int ref)
{
	if (m->fail) {
		m->fail->kind = MAP_FAIL_ARG;
		m->fail->ref = ref;
		m->fail->arg = i;
		m->fail->got = a->type;
		m->fail->want = want;
	}
	return 0;
}

static void map_fail_named (MapCtx *m, int kind, const CallArg *a, uint32_t i)
{
	if (!m->fail) return;
	m->fail->kind = kind;
	m->fail->arg = i;
	m->fail->name = a->name;
	m->fail->name_len = a->name_len;
}

static void map_fail_kind (MapCtx *m, int kind, uint32_t i)
{
	if (!m->fail) return;
	m->fail->kind = kind;
	m->fail->arg = i;
}

static int map_named (MapCtx *m, const CallArg *a, uint32_t i)
{
	if (m->p->typed_vararg || m->p->c_vararg) {
		map_fail_kind(m, MAP_FAIL_ARITY, i);
		return 0;
	}
	uint32_t pi = param_named(m->s, m->p, a->name, a->name_len);
	if (pi == NO_NODE) {
		map_fail_named(m, MAP_FAIL_NAMED, a, i);
		return 0;
	}
	if (m->claimed[pi]) {
		map_fail_named(m, MAP_FAIL_DUP, a, i);
		return 0;
	}
	m->claimed[pi] = 1;
	m->map[i].param = pi;
	ASTNode *pn = m->s->ast->nodes + m->p->nodes[pi];
	int score = arg_param_score(m->s, a, pn);
	if (score < 0) return map_fail_arg(m, a, i, pn->data_type, (pn->flags & NODE_FLAG_REF_LOWERED) != 0);
	m->cost += (uint32_t)score;
	return 1;
}

static int map_spread (MapCtx *m, const CallArg *a, uint32_t i)
{
	if (!m->p->typed_vararg || i + 1 != m->sh->count) {
		map_fail_kind(m, MAP_FAIL_SPREAD, i);
		return 0;
	}
	int score = spread_score(m->s, a, m->p);
	if (score < 0) {
		TypeId slice = m->s->ast->nodes[m->p->nodes[m->p->count - 1]].data_type;

		map_fail_kind(m, MAP_FAIL_SPREAD, i);
		if (m->fail) m->fail->want = slice;
		return 0;
	}
	m->cost += (uint32_t)score;
	m->variadic = 1;
	m->map[i].extra = 1;
	return 1;
}

static int map_positional_param (MapCtx *m, const CallArg *a, uint32_t i)
{
	uint32_t pi = m->pos++;

	if (m->claimed[pi]) {
		map_fail_kind(m, MAP_FAIL_ARITY, i);
		return 0;
	}
	m->claimed[pi] = 1;
	m->map[i].param = pi;
	ASTNode *pn = m->s->ast->nodes + m->p->nodes[pi];
	int score = arg_param_score(m->s, a, pn);
	if (score < 0) return map_fail_arg(m, a, i, pn->data_type, (pn->flags & NODE_FLAG_REF_LOWERED) != 0);
	m->cost += (uint32_t)score;
	return 1;
}

static int map_positional (MapCtx *m, const CallArg *a, uint32_t i)
{
	if (m->pos < m->p->fixed) return map_positional_param(m, a, i);
	if (m->p->c_vararg) return 1;
	if (!m->p->typed_vararg) {
		map_fail_kind(m, MAP_FAIL_ARITY, i);
		return 0;
	}
	int score = typed_extra_score(m->s, a, m->p);
	if (score < 0) {
		TypeId slice = m->s->ast->nodes[m->p->nodes[m->p->count - 1]].data_type;

		return map_fail_arg(m, a, i, types[slice].base, 0);
	}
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

static int map_candidate_ex (Sema *s, const FnParams *p, const CallShape *sh, ArgMap *map, MapResult *res, MapFailure *fail)
{
	MapCtx m = { s, p, sh, map, NULL, 0, 0, 0, 0, fail };

	if (fail) memset(fail, 0, sizeof(*fail));
	m.claimed = arena_alloc(s->arena, p->count ? p->count : 1);
	memset(m.claimed, 0, p->count);
	if (p->implicit_self) {
		if (!p->count) return 0;
		m.claimed[0] = 1;
		m.pos = 1;
	}
	for (uint32_t i = 0; i < sh->count; i++) {
		if (map_arg(&m, i)) continue;
		if (fail && fail->kind == MAP_FAIL_NONE) {
			fail->kind = MAP_FAIL_ARITY;
			fail->arg = i;
		}
		return 0;
	}
	for (uint32_t i = 0; i < p->fixed; i++) {
		if (m.claimed[i]) continue;
		if (s->ast->nodes[p->nodes[i]].child != NO_NODE) { m.defaults++; continue; }
		if (fail) {
			fail->kind = MAP_FAIL_ARITY;
			fail->arg = sh->count;
		}
		return 0;
	}
	res->cost = m.cost;
	res->defaults = m.defaults;
	res->variadic = m.variadic;
	return 1;
}

static inline int map_candidate (Sema *s, const FnParams *p, const CallShape *sh, ArgMap *map, MapResult *res)
{
	return map_candidate_ex(s, p, sh, map, res, NULL);
}

static char *vformat_alloc (Arena *a, const char *fmt, va_list ap)
{
	va_list copy;
	int n;

	va_copy(copy, ap);
	n = vsnprintf(NULL, 0, fmt, copy);
	va_end(copy);
	if (n < 0) n = 0;
	char *out = arena_alloc(a, (size_t)n + 1);
	vsnprintf(out, (size_t)n + 1, fmt, ap);
	return out;
}

static char *format_alloc (Arena *a, const char *fmt, ...)
{
	va_list ap;
	char *out;

	va_start(ap, fmt);
	out = vformat_alloc(a, fmt, ap);
	va_end(ap);
	return out;
}

static void cand_note (Sema *s, uint32_t decl, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	char *reason = vformat_alloc(s->arena, fmt, ap);
	va_end(ap);
	const char *label = tmpl_decl_label(s, decl);
	char *msg = format_alloc(s->arena, "candidate '%s' rejected: %s", label, reason);
	ErrorSrc src = { s->err->file, s->err->src };
	TmplInfo *info = tmpl_find_info(s, decl);

	if (info && info->origin_src && info->origin_file) {
		src.file = info->origin_file;
		src.src = info->origin_src;
	}
	error_report_src(s->err, &src, ERR_NOTE, node_loc(s->ast->nodes + decl), "%s", msg);
}

static void fn_arity_range (Sema *s, const FnParams *p, uint32_t *min, uint32_t *max)
{
	uint32_t start = p->implicit_self ? 1 : 0;
	uint32_t lo = 0;

	for (uint32_t i = start; i < p->fixed; i++)
		if (s->ast->nodes[p->nodes[i]].child == NO_NODE) lo++;
	*min = lo;
	*max = (p->c_vararg || p->typed_vararg) ? UINT32_MAX : p->fixed - start;
}

static char *arity_reason (Sema *s, uint32_t got, uint32_t min, uint32_t max)
{
	if (min == max)
		return format_alloc(s->arena, "wrong number of arguments (got %u, expected %u)", got, min);
	if (got < min)
		return format_alloc(s->arena, "too few arguments (got %u, expected at least %u)", got, min);
	return format_alloc(s->arena, "too many arguments (got %u, expected at most %u)", got, max);
}

typedef struct CandDiag {
	Sema *s;
	const CallShape *sh;
	const TypeId *exp;
	uint16_t exp_count;
	int dot_form;
} CandDiag;

static const char *map_want_text (Sema *s, const MapFailure *fail)
{
	if (fail->want == TYPE_ERROR || !fail->want) return "?";
	if (fail->ref && type_kind(fail->want) == TK_PTR)
		return format_alloc(s->arena, "&%s", type_display_name(types[fail->want].base));
	return type_display_name(fail->want);
}

static void diag_arg_failure (Sema *s, uint32_t decl, const MapFailure *fail)
{
	const char *want = map_want_text(s, fail);

	if (fail->got == TYPE_ERROR || !fail->got) cand_note(s, decl, "argument %u does not match parameter type '%s'", fail->arg + 1, want);
	else cand_note(s, decl, "argument %u has type '%s', expected '%s'", fail->arg + 1, type_display_name(fail->got), want);
}

static void diag_map_failure (Sema *s, uint32_t decl, const FnParams *p, const MapFailure *fail, uint32_t got_args)
{
	if (fail->kind == MAP_FAIL_ARITY) {
		uint32_t min, max;

		fn_arity_range(s, p, &min, &max);
		cand_note(s, decl, "%s", arity_reason(s, got_args, min, max));
	} else if (fail->kind == MAP_FAIL_NAMED) {
		cand_note(s, decl, "unknown named argument '%.*s'", (int)fail->name_len, fail->name);
	} else if (fail->kind == MAP_FAIL_DUP) {
		cand_note(s, decl, "argument for parameter '%.*s' is given more than once", (int)fail->name_len, fail->name);
	} else if (fail->kind == MAP_FAIL_SPREAD) {
		if (fail->want != TYPE_ERROR && fail->want) cand_note(s, decl, "spread argument does not match parameter type '%s'", type_display_name(fail->want));
		else cand_note(s, decl, "spread argument is not valid for this candidate");
	} else if (fail->kind == MAP_FAIL_ARG) {
		diag_arg_failure(s, decl, fail);
	}
}

static void diag_concrete_candidate (const CandDiag *d, uint32_t decl)
{
	Sema *s = d->s;
	FnParams p;
	MapFailure fail;
	MapResult res;
	ArgMap *map = arena_alloc(s->arena, sizeof(ArgMap) * (d->sh->count + 2u));

	memset(map, 0, sizeof(ArgMap) * (d->sh->count + 2u));
	load_fn_params(s, decl, &p);
	p.implicit_self = d->dot_form && class_fn_has_self(s, decl) != 0;
	if (map_candidate_ex(s, &p, d->sh, map, &res, &fail))
		return;
	diag_map_failure(s, decl, &p, &fail, d->sh->count);
}

static void diag_why_failure (const CandDiag *d, uint32_t tdecl, const TmplWhy *why)
{
	Sema *s = d->s;

	if (why->kind == TMPL_WHY_ARITY) {
		cand_note(s, tdecl, "%s", arity_reason(s, why->got_args, why->min_args, why->max_args));
	} else if (why->kind == TMPL_WHY_NAMED) {
		cand_note(s, tdecl, "unknown named argument '%.*s'", (int)why->name_len, why->name);
	} else if (why->kind == TMPL_WHY_DUPLICATE) {
		cand_note(s, tdecl, "argument for parameter '%.*s' is given more than once", (int)why->name_len, why->name);
	} else if (why->kind == TMPL_WHY_SPREAD) {
		cand_note(s, tdecl, "spread argument is not valid for this candidate");
	} else if (why->kind == TMPL_WHY_ARG_TYPE && why->got != TYPE_ERROR && why->got) {
		cand_note(s, tdecl, "argument %d has type '%s', expected '%s'", why->arg + 1, type_display_name(why->got), why->want_text ? why->want_text : "?");
	} else {
		cand_note(s, tdecl, "argument %d does not match parameter type '%s'", why->arg + 1, why->want_text ? why->want_text : "?");
	}
}

static void diag_infer_failure (const CandDiag *d, uint32_t tdecl, const TmplWhy *why, uint32_t pc)
{
	Sema *s = d->s;

	if (why->kind == TMPL_WHY_EXPLICIT) cand_note(s, tdecl, "wrong number of template arguments (got %u, expected %u)", (unsigned)d->exp_count, (unsigned)pc);
	else if (why->name) cand_note(s, tdecl, "cannot infer template argument '%.*s'", (int)why->name_len, why->name);
	else cand_note(s, tdecl, "cannot infer template arguments");
}

static void diag_template_preview (const CandDiag *d, uint32_t tdecl, const TypeId *args, uint16_t cnt)
{
	Sema *s = d->s;
	int eph = 0;
	uint32_t mark = s->ast->count;
	uint32_t fx_mark = s->type_fx_count;
	uint32_t prev = tmpl_preview(s, tdecl, args, cnt, &eph);

	if (prev == NO_NODE) {
		if (eph && s->ast->count > mark) s->ast->count = mark;
		if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
		cand_note(s, tdecl, "cannot instantiate template with these arguments");
		return;
	}
	FnParams p;
	MapFailure fail;
	MapResult res;
	ArgMap *map = arena_alloc(s->arena, sizeof(ArgMap) * (d->sh->count + 2u));

	memset(map, 0, sizeof(ArgMap) * (d->sh->count + 2u));
	load_fn_params(s, prev, &p);
	p.implicit_self = d->dot_form && class_fn_has_self(s, prev) != 0;
	if (!map_candidate_ex(s, &p, d->sh, map, &res, &fail))
		diag_map_failure(s, tdecl, &p, &fail, d->sh->count);
	else cand_note(s, tdecl, "arguments do not match");
	if (eph && s->ast->count > mark) s->ast->count = mark;
	if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
}

static void diag_template_candidate (const CandDiag *d, uint32_t tdecl)
{
	Sema *s = d->s;
	uint32_t pc = tmpl_param_count(s, tdecl);

	if (!pc || pc > 64) {
		cand_note(s, tdecl, "invalid template parameter list");
		return;
	}
	if (d->exp_count && (uint32_t)d->exp_count != pc) {
		cand_note(s, tdecl, "wrong number of template arguments (got %u, expected %u)", (unsigned)d->exp_count, (unsigned)pc);
		return;
	}
	TypeId *args = arena_alloc(s->arena, sizeof(TypeId) * pc);
	uint16_t cnt = 0;
	int missing = -1;
	TmplWhy why;
	int skip_self = d->dot_form && class_fn_has_self(s, tdecl) != 0;

	memset(&why, 0, sizeof(why));
	int r = tmpl_infer_args(s, tdecl, d->sh, skip_self, d->exp, d->exp_count, args, &cnt, &missing, &why);
	if (r == 0) {
		diag_infer_failure(d, tdecl, &why, pc);
		return;
	}
	if (r < 0) {
		diag_why_failure(d, tdecl, &why);
		return;
	}
	char *creason = tmpl_constraint_fail_reason(s, tdecl, args, cnt);

	if (creason) {
		cand_note(s, tdecl, "%s", creason);
		return;
	}
	diag_template_preview(d, tdecl, args, cnt);
}

static void report_candidate_decls (const uint32_t *decls, uint32_t count, const CandDiag *d)
{
	for (uint32_t i = 0; i < count; i++) {
		uint32_t decl = decls[i];
		int dup = 0;

		for (uint32_t j = 0; j < i; j++)
			if (decls[j] == decl) { dup = 1; break; }
		if (dup) continue;
		if (is_tmpl_decl(d->s, decl)) diag_template_candidate(d, decl);
		else diag_concrete_candidate(d, decl);
	}
}

static void report_candidate_list (const CandDiag *d, const CandList *all)
{
	uint32_t *decls = arena_alloc(d->s->arena, sizeof(uint32_t) * (all->count ? all->count : 1));

	for (uint32_t i = 0; i < all->count; i++) decls[i] = all->items[i].decl;
	report_candidate_decls(decls, all->count, d);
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

static int pick_candidate (Sema *s, const CandList *cands, const CallShape *sh, CandPick *best)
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
		error_report(s->err, ERR_ERROR, node_loc(n), "overloaded function '%.*s' cannot be used here without" " an explicit function-pointer type", (int)n->len, n->str);
	else if (hits > 1)
		error_report(s->err, ERR_ERROR, node_loc(n), "ambiguous overloaded function '%.*s' for type %s", (int)n->len, n->str, type_display_name(want));
	else error_report(s->err, ERR_ERROR, node_loc(n), "no overload of '%.*s' matches type %s", (int)n->len, n->str, type_display_name(want));
}

int sema_fn_value_expected (Sema *s, uint32_t idx, TypeId want)
{
	CandList l = {0};
	ASTNode *n = s->ast->nodes + idx;

	if (n->type != NODE_ID) return 0;
	if (n->tmpl != NO_TMPL) return sema_resolve_tmpl_value(s, idx, want);
	collect_fn_cands(s, n, &l);
	if (!l.count) return 0;
	uint32_t hits;
	uint32_t hit = pick_fn_value(s, &l, want, &hits);
	if (hits == 1) {
		ASTNode *decl = s->ast->nodes + s->table.symbols[hit].decl;

		if (decl->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)) {
			error_report(s->err, ERR_ERROR, node_loc(n), "the %s of class '%s' cannot be used as a value", decl->flags & NODE_FLAG_INIT ? "initializer" : "destructor", type_display_name(s->table.symbols[hit].owner));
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

static uint32_t *tmpl_filter_arity (Sema *s, uint32_t *tdecls, uint32_t tcount, uint16_t exp_count, uint32_t *mcount)
{
	uint32_t *match = arena_alloc(s->arena, sizeof(uint32_t) * (tcount ? tcount : 1));
	uint32_t n = 0;

	for (uint32_t i = 0; i < tcount; i++)
		if (tmpl_param_count(s, tdecls[i]) == exp_count) match[n++] = tdecls[i];
	*mcount = n;
	return match;
}

static inline uint32_t tmpl_run_explicit (Sema *s, uint32_t tdecl, const TypeId *exp, uint16_t exp_count, uint32_t idx)
{
	if (!tmpl_check_constraints(s, tdecl, exp, exp_count, idx, 1)) return NO_NODE;
	return tmpl_instantiate(s, tdecl, exp, exp_count, idx);
}

static uint32_t tmpl_instantiate_pick (Sema *s, uint32_t idx, const CallShape *sh, TmplEval *ev)
{
	uint32_t inst = tmpl_instantiate(s, ev->decl, ev->args, ev->nargs, idx);

	if (inst == NO_NODE) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return NO_NODE;
	}
	CandPick pick = ev->pick;
	pick.decl = inst;
	pick.sym = s->ast->nodes[inst].sym;
	install_pre_args(s, sh, &pick);
	return inst;
}

typedef struct ValueSel {
	Sema *s;
	uint32_t idx;
	TypeId want;
	TypeId *exp;
	uint16_t exp_count;
	uint32_t chosen_t;
	uint32_t hits;
	uint32_t first_t;
	int have_fail;
	TmplEval first_fail;
} ValueSel;

static void tmpl_value_eval (ValueSel *vs, uint32_t tdecl)
{
	Sema *s = vs->s;
	TmplEval *ff = &vs->first_fail;

	if (!tmpl_check_constraints(s, tdecl, vs->exp, vs->exp_count, vs->idx, 0)) {
		if (!vs->have_fail) {
			ff->decl = tdecl;
			ff->args = vs->exp;
			ff->nargs = vs->exp_count;
			vs->have_fail = 1;
		}
		return;
	}
	int eph = 0;
	uint32_t mark = s->ast->count;
	uint32_t fx_mark = s->type_fx_count;
	uint32_t prev = tmpl_preview(s, tdecl, vs->exp, vs->exp_count, &eph);

	if (prev == NO_NODE) {
		if (eph && s->ast->count > mark) s->ast->count = mark;
		if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
		return;
	}
	if (!vs->first_t) vs->first_t = tdecl;
	if (vs->want == TYPE_ERROR) {
		vs->chosen_t = tdecl;
		vs->hits++;
		if (eph && s->ast->count > mark) s->ast->count = mark;
		if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
		return;
	}
	TypeId ft = build_fn_value(s, prev);
	if (eph && s->ast->count > mark) s->ast->count = mark;
	if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
	if (ft != TYPE_ERROR && (ft == vs->want || type_canon(ft) == type_canon(vs->want))) {
		vs->chosen_t = tdecl;
		vs->hits++;
	}
}

static int tmpl_value_no_hits (ValueSel *vs)
{
	Sema *s = vs->s;

	if (vs->have_fail) {
		tmpl_check_constraints(s, vs->first_fail.decl, vs->first_fail.args, vs->first_fail.nargs, vs->idx, 1);
	} else if (vs->want == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + vs->idx), "overloaded function '%.*s' cannot be used here without an explicit function-pointer type", (int)s->ast->nodes[vs->idx].len, s->ast->nodes[vs->idx].str);
	} else {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + vs->idx), "no overload of '%.*s' matches type %s", (int)s->ast->nodes[vs->idx].len, s->ast->nodes[vs->idx].str, type_display_name(vs->want));
	}
	s->ast->nodes[vs->idx].data_type = TYPE_ERROR;
	return 0;
}

static int tmpl_value_finish (ValueSel *vs, uint32_t chosen_t)
{
	Sema *s = vs->s;
	uint32_t idx = vs->idx;

	if (!tmpl_check_constraints(s, chosen_t, vs->exp, vs->exp_count, idx, 1)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	uint32_t chosen_inst = tmpl_instantiate(s, chosen_t, vs->exp, vs->exp_count, idx);
	if (chosen_inst == NO_NODE) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	uint32_t sym = s->ast->nodes[chosen_inst].sym;
	ASTNode *decl = s->ast->nodes + s->table.symbols[sym].decl;
	if (decl->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "the %s of class '%s' cannot be used as a value", decl->flags & NODE_FLAG_INIT ? "initializer" : "destructor", type_display_name(s->table.symbols[sym].owner));
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	check_method_visibility(s, sym, idx);
	TypeId ft = s->table.symbols[sym].fn_type;
	if (ft == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "'%.*s' cannot be used as a value; it has optional or variadic parameters", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	if (vs->want != TYPE_ERROR && ft != vs->want && type_canon(ft) != type_canon(vs->want)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "no overload of '%.*s' matches type %s", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str, type_display_name(vs->want));
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	ASTNode *n = s->ast->nodes + idx;
	n->sym = sym;
	n->data_type = vs->want == TYPE_ERROR ? ft : type_unconst_of(ft);
	if (sym != s->curr_fn) s->table.symbols[sym].read = 1;
	return 1;
}

int sema_resolve_tmpl_value (Sema *s, uint32_t idx, TypeId want)
{
	CandList all = {0};

	collect_fn_cands(s, s->ast->nodes + idx, &all);
	uint32_t *tdecls = arena_alloc(s->arena, sizeof(uint32_t) * (all.count + 1u));
	uint32_t tcount = tmpl_collect(s, &all, tdecls);
	if (!tcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "'%.*s' is not a template", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	TypeId exp[64];
	ValueSel vs = { .s = s, .idx = idx, .want = want, .exp = exp };
	uint32_t use = idx;

	if (!tmpl_resolve_explicit_args(s, idx, exp, &vs.exp_count, &use)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	uint32_t mcount;
	uint32_t *match = tmpl_filter_arity(s, tdecls, tcount, vs.exp_count, &mcount);
	if (!mcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "wrong number of template arguments in '%.*s': got %u, expected %u", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str, (unsigned)vs.exp_count, (unsigned)tmpl_param_count(s, tdecls[0]));
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	for (uint32_t i = 0; i < mcount; i++) tmpl_value_eval(&vs, match[i]);
	if (!vs.hits) return tmpl_value_no_hits(&vs);
	if (vs.hits > 1) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "ambiguous overloaded function '%.*s' for type %s", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str, want == TYPE_ERROR ? "function pointer" : type_display_name(want));
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 0;
	}
	return tmpl_value_finish(&vs, vs.chosen_t);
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

static int pick_method_candidate (Sema *s, const CandList *cands, const CallShape *sh, int dot_form, CandPick *best)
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

static int tmpl_select_eval (Sema *s, const CallShape *sh, uint32_t *tdecls, uint32_t tcount, const TypeId *exp, uint16_t exp_count, int dot_form, TmplEval *best, TmplEval *fail_cons, TmplEval *fail_infer, int *missing_out, uint32_t *ties_out)
{
	int have_best = 0;
	uint32_t ties = 0;
	int missing = -1;

	memset(fail_cons, 0, sizeof(*fail_cons));
	memset(fail_infer, 0, sizeof(*fail_infer));
	for (uint32_t i = 0; i < tcount; i++) {
		TmplEval ev;
		int miss = -1;
		int r = tmpl_eval_candidate(s, tdecls[i], sh, exp, exp_count, dot_form, &ev, &miss);

		if (r == 2) { if (!fail_cons->args) *fail_cons = ev; continue; }
		if (r == 3) {
			if (!fail_infer->args) { *fail_infer = ev; missing = miss; }
			continue;
		}
		if (r != 1) continue;
		if (!have_best || tuple_better(&ev.pick, &best->pick)) {
			*best = ev;
			have_best = 1;
			ties = 1;
		} else if (ev.pick.cost == best->pick.cost
				&& ev.pick.defaults == best->pick.defaults
				&& ev.pick.pref == best->pick.pref
				&& ev.pick.variadic == best->pick.variadic) ties++;
	}
	*missing_out = missing;
	*ties_out = ties;
	return have_best ? (ties == 1 ? 1 : 2) : 0;
}

typedef struct MethodResolve {
	Sema *s;
	uint32_t idx;
	const MethodRef *ref;
	const CandList *all;
	uint32_t *tdecls;
	uint32_t tcount;
	uint32_t *chosen;
	TypeId exp[64];
	uint16_t exp_count;
	uint32_t use;
	CallShape sh;
} MethodResolve;

static int method_multi_explicit (MethodResolve *m, uint32_t *match, uint32_t mcount)
{
	Sema *s = m->s;
	TmplEval best, fc, fi;
	uint32_t ties;
	int missing;
	int r = tmpl_select_eval(s, &m->sh, match, mcount, m->exp, m->exp_count, m->ref->dot_form, &best, &fc, &fi, &missing, &ties);

	if (r == 0) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "no overload of '%.*s' matches the arguments", (int)m->ref->len, m->ref->name);
		CandDiag d = { s, &m->sh, m->exp, m->exp_count, m->ref->dot_form };

		report_candidate_decls(match, mcount, &d);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	if (r == 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "ambiguous call to overloaded '%.*s'", (int)m->ref->len, m->ref->name);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	uint32_t inst = tmpl_instantiate_pick(s, m->idx, &m->sh, &best);
	if (inst == NO_NODE) return 2;
	*m->chosen = inst;
	return 1;
}

static int method_explicit (MethodResolve *m)
{
	Sema *s = m->s;

	if (!tmpl_resolve_explicit_args(s, m->idx, m->exp, &m->exp_count, &m->use)) {
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	if (!m->tcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "'%.*s' is not a template method", (int)m->ref->len, m->ref->name);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	uint32_t mcount;
	uint32_t *match = tmpl_filter_arity(s, m->tdecls, m->tcount, m->exp_count, &mcount);
	if (!mcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "wrong number of template arguments in call to '%.*s'", (int)m->ref->len, m->ref->name);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	if (mcount == 1) {
		uint32_t inst = tmpl_run_explicit(s, match[0], m->exp, m->exp_count, m->idx);
		if (inst == NO_NODE) {
			s->ast->nodes[m->idx].data_type = TYPE_ERROR;
			return 2;
		}
		CandPick pick;
		if (tmpl_score_decl(s, inst, &m->sh, m->ref->dot_form, &pick)) {
			pick.sym = s->ast->nodes[inst].sym;
			install_pre_args(s, &m->sh, &pick);
		}
		*m->chosen = inst;
		return 1;
	}
	return method_multi_explicit(m, match, mcount);
}

static int method_concrete (MethodResolve *m, const CandList *concrete)
{
	Sema *s = m->s;
	CandPick pick;

	if (!concrete->count) return 0;
	int kind = pick_method_candidate(s, concrete, &m->sh, m->ref->dot_form, &pick);
	if (kind == 1) {
		*m->chosen = pick.decl;
		install_pre_args(s, &m->sh, &pick);
		s->ast->nodes[m->idx].sym = pick.sym;
		return 1;
	}
	if (kind == 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "ambiguous call to overloaded '%.*s'", (int)m->ref->len, m->ref->name);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	return 0;
}

static int tmpl_single_error (Sema *s, TmplEval *ev, uint32_t idx, int r, int missing, const char *name, uint16_t len)
{
	if (r == 2) tmpl_report_constraint_fail(s, ev, idx);
	else if (r == 3) tmpl_report_infer_fail(s, ev->decl, missing, idx);
	else if (ev->shape_fail) tmpl_report_shape_error(s, ev, idx, name, len);
	else return 0;
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return 1;
}

static int method_single (MethodResolve *m, uint32_t tdecl)
{
	Sema *s = m->s;
	TmplEval ev;
	int missing = -1;
	int r = tmpl_eval_candidate(s, tdecl, &m->sh, NULL, 0, m->ref->dot_form, &ev, &missing);

	if (r != 1 && tmpl_single_error(s, &ev, m->idx, r, missing, m->ref->name, m->ref->len))
		return 2;
	if (r == 1) {
		uint32_t inst = tmpl_instantiate_pick(s, m->idx, &m->sh, &ev);
		if (inst == NO_NODE) return 2;
		*m->chosen = inst;
		return 1;
	}
	if (ev.args) {
		uint32_t inst = tmpl_instantiate(s, tdecl, ev.args, ev.nargs, m->idx);
		if (inst == NO_NODE) {
			s->ast->nodes[m->idx].data_type = TYPE_ERROR;
			return 2;
		}
		*m->chosen = inst;
		return 1;
	}
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "no overload of '%.*s' matches the arguments", (int)m->ref->len, m->ref->name);
	s->ast->nodes[m->idx].data_type = TYPE_ERROR;
	return 2;
}

static int method_multi (MethodResolve *m)
{
	Sema *s = m->s;
	TmplEval best, fc, fi;
	uint32_t ties;
	int missing;
	int r = tmpl_select_eval(s, &m->sh, m->tdecls, m->tcount, NULL, 0, m->ref->dot_form, &best, &fc, &fi, &missing, &ties);

	if (r == 0) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "no overload of '%.*s' matches the arguments", (int)m->ref->len, m->ref->name);
		CandDiag d = { s, &m->sh, NULL, 0, m->ref->dot_form };

		report_candidate_list(&d, m->all);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	if (r == 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + m->idx), "ambiguous call to overloaded '%.*s'", (int)m->ref->len, m->ref->name);
		s->ast->nodes[m->idx].data_type = TYPE_ERROR;
		return 2;
	}
	uint32_t inst = tmpl_instantiate_pick(s, m->idx, &m->sh, &best);
	if (inst == NO_NODE) return 2;
	*m->chosen = inst;
	return 1;
}

int sema_resolve_method (Sema *s, uint32_t idx, const MethodRef *ref, uint32_t *chosen)
{
	CandList all = {0};
	CandList concrete = {0};
	MethodResolve m = { .s = s, .idx = idx, .ref = ref, .all = &all, .chosen = chosen, .use = idx };

	collect_class_cands(s, ref->cls, ref->name, ref->len, &all);
	if (!all.count) return 0;
	m.tdecls = arena_alloc(s->arena, sizeof(uint32_t) * (all.count + 1u));
	m.tcount = tmpl_collect(s, &all, m.tdecls);
	tmpl_collect_concrete(s, &all, &concrete);
	int has_explicit = s->ast->nodes[idx].tmpl != NO_TMPL;

	if (!has_explicit && !m.tcount && concrete.count <= 1) return 0;
	shape_fill(s, idx, &m.sh);
	if (has_explicit) return method_explicit(&m);
	int r = method_concrete(&m, &concrete);
	if (r) return r;
	if (m.tcount == 1 && concrete.count == 0)
		return method_single(&m, m.tdecls[0]);
	return method_multi(&m);
}

static int tmpl_score_decl (Sema *s, uint32_t decl, const CallShape *sh, int dot_form, CandPick *pick)
{
	FnParams p;
	int self = class_fn_has_self(s, decl) != 0;
	int pref = (dot_form ? !self : self) ? 1 : 0;

	load_fn_params(s, decl, &p);
	p.implicit_self = dot_form && self;
	ArgMap *map = arena_alloc(s->arena, sizeof(ArgMap) * (sh->count + 2u));

	memset(map, 0, sizeof(ArgMap) * (sh->count + 2u));
	MapResult res;

	if (!map_candidate(s, &p, sh, map, &res)) return 0;
	pick->sym = NO_SYMBOL;
	pick->decl = decl;
	pick->cost = res.cost;
	pick->defaults = res.defaults;
	pick->pref = pref;
	pick->variadic = res.variadic;
	pick->map = map;
	return 1;
}

/* 1 = viable, 2 = constraint failed, 3 = cannot infer, 0 = nonviable */
static int tmpl_eval_candidate (Sema *s, uint32_t tdecl, const CallShape *sh, const TypeId *exp, uint16_t exp_count, int dot_form, TmplEval *ev, int *missing)
{
	uint32_t pc = tmpl_param_count(s, tdecl);

	if (!pc || pc > 64) return 0;
	if (exp_count && pc != exp_count) return 0;
	TypeId *args = arena_alloc(s->arena, sizeof(TypeId) * pc);
	uint16_t cnt = 0;
	int skip_self = dot_form && class_fn_has_self(s, tdecl) != 0;
	memset(ev, 0, sizeof(*ev));
	int r = tmpl_infer_args(s, tdecl, sh, skip_self, exp, exp_count, args, &cnt, missing, &ev->why);

	ev->decl = tdecl;
	ev->args = args;
	ev->nargs = cnt;
	if (r == 0) return 3;
	if (r < 0) {
		ev->shape_fail = 1;
		return 0;
	}
	if (!tmpl_check_constraints(s, tdecl, args, cnt, 0, 0)) return 2;
	int eph = 0;
	uint32_t mark = s->ast->count;
	uint32_t fx_mark = s->type_fx_count;
	uint32_t prev = tmpl_preview(s, tdecl, args, cnt, &eph);

	if (prev == NO_NODE) {
		if (eph && s->ast->count > mark) s->ast->count = mark;
		if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
		return 0;
	}
	CandPick pick;
	int scored = tmpl_score_decl(s, prev, sh, dot_form, &pick);
	if (eph && s->ast->count > mark) s->ast->count = mark;
	if (eph && s->type_fx_count > fx_mark) s->type_fx_count = fx_mark;
	if (!scored) return 0;
	ev->preview = prev;
	ev->pick = pick;
	return 1;
}

static inline void tmpl_report_constraint_fail (Sema *s, TmplEval *ev, uint32_t idx)
{
	if (ev->args) tmpl_check_constraints(s, ev->decl, ev->args, ev->nargs, idx, 1);
}

static void tmpl_report_infer_fail (Sema *s, uint32_t tdecl, int missing, uint32_t idx)
{
	ASTNode *fn = s->ast->nodes + tdecl;
	uint32_t p = fn->tmpl;
	uint32_t i = 0;
	const char *name = "T";
	uint16_t len = 1;

	while (p != NO_TMPL && p != NO_NODE) {
		if ((int)i == missing || (missing < 0 && i == 0)) {
			name = s->ast->nodes[p].str;
			len = s->ast->nodes[p].len;
			break;
		}
		i++;
		p = s->ast->nodes[p].next_bro;
	}
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "cannot infer template argument '%.*s' for '%.*s';" " use explicit type arguments", (int)len, name, (int)fn->len, fn->str);
}

static void tmpl_install_call (Sema *s, uint32_t idx, uint32_t inst, const CallShape *sh, const CandPick *pick)
{
	uint32_t sym = s->ast->nodes[inst].sym;
	CandPick chosen = *pick;
	

	chosen.decl = inst;
	chosen.sym = sym;
	s->ast->nodes[idx].sym = sym;
	if (sym != s->curr_fn) s->table.symbols[sym].read = 1;
	install_pre_args(s, sh, &chosen);
	check_call_args(s, idx, inst);
	sema_pre_args_clear(s);
	s->ast->nodes[idx].data_type = type_unconst_of(s->table.symbols[sym].type);
}

static int tmpl_select_and_call (Sema *s, uint32_t idx, const CallShape *sh, uint32_t *tdecls, uint32_t tcount, const TypeId *exp, uint16_t exp_count, int dot_form)
{
	TmplEval best, fc, fi;
	uint32_t ties;
	int missing;
	int r = tmpl_select_eval(s, sh, tdecls, tcount, exp, exp_count, dot_form, &best, &fc, &fi, &missing, &ties);

	(void)fc;
	(void)fi;
	(void)missing;
	if (r == 1) {
		uint32_t inst = tmpl_instantiate(s, best.decl, best.args, best.nargs, idx);
		if (inst == NO_NODE) {
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return 1;
		}
		tmpl_install_call(s, idx, inst, sh, &best.pick);
		return 1;
	}
	if (r == 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "ambiguous call to overloaded '%.*s'", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return 0;
}

static int tmpl_try_single_explicit (Sema *s, uint32_t idx, const CallShape *sh, uint32_t tdecl, const TypeId *exp, uint16_t exp_count)
{
	ASTNode *n = s->ast->nodes + idx;

	if (!tmpl_check_constraints(s, tdecl, exp, exp_count, idx, 1)) {
		n->data_type = TYPE_ERROR;
		return 1;
	}
	uint32_t inst = tmpl_instantiate(s, tdecl, exp, exp_count, idx);

	if (inst == NO_NODE) {
		n->data_type = TYPE_ERROR;
		return 1;
	}
	uint32_t sym = s->ast->nodes[inst].sym;
	n = s->ast->nodes + idx;
	n->sym = sym;
	if (sym != s->curr_fn) s->table.symbols[sym].read = 1;
	CandPick pick;
	int scored = tmpl_score_decl(s, inst, sh, 0, &pick);

	if (scored) {
		pick.sym = sym;
		install_pre_args(s, sh, &pick);
	}
	check_call_args(s, idx, inst);
	if (scored) sema_pre_args_clear(s);
	s->ast->nodes[idx].data_type = type_unconst_of(s->table.symbols[sym].type);
	return 1;
}

static uint32_t tmpl_collect (Sema *s, const CandList *all, uint32_t *tdecls)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < all->count; i++) {
		if (!is_tmpl_decl(s, all->items[i].decl)) continue;
		int dup = 0;
		for (uint32_t j = 0; j < n; j++)
			if (tdecls[j] == all->items[i].decl) dup = 1;
		if (!dup) tdecls[n++] = all->items[i].decl;
	}
	return n;
}

static void tmpl_collect_concrete (Sema *s, const CandList *all, CandList *out)
{
	for (uint32_t i = 0; i < all->count; i++)
		if (!is_tmpl_decl(s, all->items[i].decl)) {
			if (out->count == out->cap) {
				uint32_t cap = out->cap ? out->cap << 1 : 8;
				out->items = arena_realloc(s->arena, out->items, sizeof(FnCand) * out->cap, sizeof(FnCand) * cap);
				out->cap = cap;
			}
			out->items[out->count++] = all->items[i];
		}
}

typedef struct CallResolve {
	Sema *s;
	uint32_t idx;
	uint32_t *tdecls;
	uint32_t tcount;
	TypeId exp[64];
	uint16_t exp_count;
	uint32_t use;
	CallShape sh;
} CallResolve;

static int call_plain (Sema *s, uint32_t idx, const CandList *concrete)
{
	CallShape sh;
	CandPick pick;

	shape_fill(s, idx, &sh);
	int kind = pick_candidate(s, concrete, &sh, &pick);
	if (kind == 0) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "no overload of '%.*s' matches the arguments", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
		CandDiag d = { s, &sh, NULL, 0, 0 };

		report_candidate_list(&d, concrete);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	if (kind == 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "ambiguous call to overloaded '%.*s'", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	accept_pick(s, idx, &pick, &sh);
	return 1;
}

static int call_explicit (CallResolve *c)
{
	Sema *s = c->s;

	if (!tmpl_resolve_explicit_args(s, c->idx, c->exp, &c->exp_count, &c->use)) {
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 1;
	}
	if (!c->tcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "'%.*s' is not a template", (int)s->ast->nodes[c->idx].len, s->ast->nodes[c->idx].str);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 1;
	}
	uint32_t mcount;
	uint32_t *match = tmpl_filter_arity(s, c->tdecls, c->tcount, c->exp_count, &mcount);
	if (!mcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "wrong number of template arguments in call to '%.*s': got %u, expected %u", (int)s->ast->nodes[c->idx].len, s->ast->nodes[c->idx].str, (unsigned)c->exp_count, (unsigned)tmpl_param_count(s, c->tdecls[0]));
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 1;
	}
	shape_fill(s, c->idx, &c->sh);
	if (mcount == 1) return tmpl_try_single_explicit(s, c->idx, &c->sh, match[0], c->exp, c->exp_count);
	if (tmpl_select_and_call(s, c->idx, &c->sh, match, mcount, c->exp, c->exp_count, 0))
		return 1;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "no overload of '%.*s' matches the arguments", (int)s->ast->nodes[c->idx].len, s->ast->nodes[c->idx].str);
	CandDiag d = { s, &c->sh, c->exp, c->exp_count, 0 };

	report_candidate_decls(match, mcount, &d);
	s->ast->nodes[c->idx].data_type = TYPE_ERROR;
	return 1;
}

static int call_concrete (CallResolve *c, const CandList *concrete)
{
	Sema *s = c->s;
	CandPick pick;

	if (!concrete->count) return 0;
	int kind = pick_candidate(s, concrete, &c->sh, &pick);
	if (kind == 1) {
		accept_pick(s, c->idx, &pick, &c->sh);
		return 1;
	}
	if (kind == 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "ambiguous call to overloaded '%.*s'", (int)s->ast->nodes[c->idx].len, s->ast->nodes[c->idx].str);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 1;
	}
	return 0;
}

static void tmpl_report_shape_error (Sema *s, TmplEval *ev, uint32_t idx, const char *name, uint16_t len)
{
	TmplWhy *w = &ev->why;

	if (w->kind == TMPL_WHY_ARITY)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "wrong number of arguments in call to '%.*s'", (int)len, name);
	else if (w->kind == TMPL_WHY_NAMED)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "unknown parameter '%.*s' in call to '%.*s'", (int)w->name_len, w->name, (int)len, name);
	else if (w->kind == TMPL_WHY_DUPLICATE)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "argument for parameter '%.*s' is given more than once", (int)w->name_len, w->name);
	else if (w->kind == TMPL_WHY_SPREAD)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "spread arguments ('...') are only allowed in a typed variadic call");
	else {
		const char *want = w->want_text ? w->want_text : "?";

		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "argument type %s does not match parameter type %s; use an explicit cast with 'as'", type_display_name(w->got), want);
	}
}

static int call_single (CallResolve *c, uint32_t tdecl)
{
	Sema *s = c->s;
	TmplEval ev;
	int missing = -1;
	int r = tmpl_eval_candidate(s, tdecl, &c->sh, NULL, 0, 0, &ev, &missing);

	if (r != 1 && tmpl_single_error(s, &ev, c->idx, r, missing, s->ast->nodes[c->idx].str, s->ast->nodes[c->idx].len))
		return 1;
	if (r == 1) {
		uint32_t inst = tmpl_instantiate(s, ev.decl, ev.args, ev.nargs, c->idx);
		if (inst == NO_NODE) {
			s->ast->nodes[c->idx].data_type = TYPE_ERROR;
			return 1;
		}
		tmpl_install_call(s, c->idx, inst, &c->sh, &ev.pick);
		return 1;
	}
	if (ev.args) {
		uint32_t inst = tmpl_instantiate(s, tdecl, ev.args, ev.nargs, c->idx);
		if (inst == NO_NODE) {
			s->ast->nodes[c->idx].data_type = TYPE_ERROR;
			return 1;
		}
		uint32_t sym = s->ast->nodes[inst].sym;
		s->ast->nodes[c->idx].sym = sym;
		if (sym != s->curr_fn) s->table.symbols[sym].read = 1;
		check_call_args(s, c->idx, inst);
		s->ast->nodes[c->idx].data_type = type_unconst_of(s->table.symbols[sym].type);
		return 1;
	}
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "no overload of '%.*s' matches the arguments", (int)s->ast->nodes[c->idx].len, s->ast->nodes[c->idx].str);
	s->ast->nodes[c->idx].data_type = TYPE_ERROR;
	return 1;
}

int sema_resolve_call (Sema *s, uint32_t idx)
{
	CandList all = {0};
	CandList concrete = {0};

	collect_fn_cands(s, s->ast->nodes + idx, &all);
	if (!all.count) return 0;
	uint32_t *tdecls = arena_alloc(s->arena, sizeof(uint32_t) * (all.count + 1u));
	uint32_t tcount = tmpl_collect(s, &all, tdecls);
	tmpl_collect_concrete(s, &all, &concrete);
	int has_explicit = s->ast->nodes[idx].tmpl != NO_TMPL;

	if (!has_explicit && !tcount) {
		if (concrete.count <= 1) return 0;
		return call_plain(s, idx, &concrete);
	}
	CallResolve c = { .s = s, .idx = idx, .tdecls = tdecls, .tcount = tcount, .use = idx };
	if (has_explicit) return call_explicit(&c);
	shape_fill(s, idx, &c.sh);
	int r = call_concrete(&c, &concrete);
	if (r) return r;
	int multi = concrete.count > 0 || tcount > 1;
	if (!multi) return call_single(&c, tdecls[0]);
	if (tcount && tmpl_select_and_call(s, idx, &c.sh, tdecls, tcount, NULL, 0, 0))
		return 1;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "no overload of '%.*s' matches the arguments", (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
	CandDiag d = { s, &c.sh, NULL, 0, 0 };

	report_candidate_list(&d, &all);
	s->ast->nodes[idx].data_type = TYPE_ERROR;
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

static void shape_fill_nodes (Sema *s, const uint32_t *nodes, uint32_t count, CallShape *sh)
{
	for (uint32_t i = 0; i < count; i++) {
		sh->args[i].arg = nodes[i];
		sh->args[i].expr = nodes[i];
		if (sema_fn_name_overloaded(s, nodes[i])) sh->args[i].deferred = 1;
		else sh->args[i].type = check_expr(s, nodes[i]);
	}
}

typedef struct OpResolve {
	Sema *s;
	const CandList *all;
	CallShape sh;
	uint32_t use;
	uint32_t *chosen;
	uint8_t op;
} OpResolve;

static int op_concrete (OpResolve *c, const CandList *concrete)
{
	Sema *s = c->s;
	CandPick pick;

	if (!concrete->count) return 0;
	int kind = pick_method_candidate(s, concrete, &c->sh, 1, &pick);
	if (kind == 1) {
		*c->chosen = pick.decl;
		install_pre_args(s, &c->sh, &pick);
		return 1;
	}
	if (kind == 2) return 3;
	return 0;
}

static int op_single (OpResolve *c, uint32_t tdecl)
{
	Sema *s = c->s;
	TmplEval ev;
	int missing = -1;
	int r = tmpl_eval_candidate(s, tdecl, &c->sh, NULL, 0, 1, &ev, &missing);

	if (r == 2) {
		tmpl_report_constraint_fail(s, &ev, c->use);
		s->ast->nodes[c->use].data_type = TYPE_ERROR;
		return 4;
	}
	if (r == 3) {
		tmpl_report_infer_fail(s, ev.decl, missing, c->use);
		s->ast->nodes[c->use].data_type = TYPE_ERROR;
		return 4;
	}
	if (r == 1) {
		uint32_t inst = tmpl_instantiate_pick(s, c->use, &c->sh, &ev);
		if (inst == NO_NODE) return 4;
		*c->chosen = inst;
		return 1;
	}
	if (ev.shape_fail) {
		const char *opn = op_spelling(c->op);
		tmpl_report_shape_error(s, &ev, c->use, opn, (uint16_t)strlen(opn));
		s->ast->nodes[c->use].data_type = TYPE_ERROR;
		return 4;
	}
	if (ev.args) {
		uint32_t inst = tmpl_instantiate(s, tdecl, ev.args, ev.nargs, c->use);
		if (inst == NO_NODE) {
			s->ast->nodes[c->use].data_type = TYPE_ERROR;
			return 4;
		}
		*c->chosen = inst;
		return 1;
	}
	return 2;
}

static int op_multi (OpResolve *c, uint32_t *tdecls, uint32_t tcount)
{
	Sema *s = c->s;
	TmplEval best, fc, fi;
	uint32_t ties;
	int missing;
	int r = tmpl_select_eval(s, &c->sh, tdecls, tcount, NULL, 0, 1, &best, &fc, &fi, &missing, &ties);

	(void)fc;
	(void)fi;
	(void)missing;
	if (r == 2) return 3;
	if (r == 1) {
		uint32_t inst = tmpl_instantiate_pick(s, c->use, &c->sh, &best);
		if (inst == NO_NODE) return 4;
		*c->chosen = inst;
		return 1;
	}
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->use), "no overload of operator '%s' matches the arguments", op_spelling(c->op));
	CandDiag d = { s, &c->sh, NULL, 0, 1 };

	report_candidate_list(&d, c->all);
	s->ast->nodes[c->use].data_type = TYPE_ERROR;
	return 4;
}

int sema_resolve_op (Sema *s, TypeId cls, uint8_t op, const uint32_t *args, uint32_t count, int checked, uint32_t *chosen, uint32_t use)
{
	CandList all = {0};
	CandList concrete = {0};

	collect_class_ops(s, cls, op, &all);
	if (!all.count) return 0;
	uint32_t *tdecls = arena_alloc(s->arena, sizeof(uint32_t) * (all.count + 1u));
	uint32_t tcount = tmpl_collect(s, &all, tdecls);
	tmpl_collect_concrete(s, &all, &concrete);
	if (!tcount && concrete.count <= 1) return 0;
	OpResolve c = { .s = s, .all = &all, .use = use, .chosen = chosen, .op = op };
	shape_alloc(s, &c.sh, count);
	if (checked) shape_fill_types(s, args, count, &c.sh);
	else shape_fill_nodes(s, args, count, &c.sh);
	int r = op_concrete(&c, &concrete);
	if (r) return r;
	if (tcount == 1 && concrete.count == 0) return op_single(&c, tdecls[0]);
	return op_multi(&c, tdecls, tcount);
}

typedef struct InitResolve {
	Sema *s;
	const CandList *all;
	uint32_t idx;
	TypeId cls;
	uint32_t *chosen;
	TypeId exp[64];
	uint16_t exp_count;
	uint32_t use;
	uint32_t *tdecls;
	uint32_t tcount;
	CallShape sh;
} InitResolve;

static int init_multi_explicit (InitResolve *c, uint32_t *match, uint32_t mcount)
{
	Sema *s = c->s;
	TmplEval best, fc, fi;
	uint32_t ties;
	int missing;
	int r = tmpl_select_eval(s, &c->sh, match, mcount, c->exp, c->exp_count, 1, &best, &fc, &fi, &missing, &ties);

	(void)fc;
	(void)fi;
	(void)missing;
	if (r == 0) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "no overload of the initializer of class '%s' matches the arguments", type_display_name(c->cls));
		CandDiag d = { s, &c->sh, c->exp, c->exp_count, 1 };

		report_candidate_decls(match, mcount, &d);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (r == 2) return 3;
	uint32_t inst = tmpl_instantiate_pick(s, c->idx, &c->sh, &best);
	if (inst == NO_NODE) return 4;
	*c->chosen = inst;
	return 1;
}

static int init_explicit (InitResolve *c)
{
	Sema *s = c->s;

	if (!tmpl_resolve_explicit_args(s, c->idx, c->exp, &c->exp_count, &c->use)) {
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (!c->tcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "'%.*s' is not a template", (int)s->ast->nodes[c->idx].len, s->ast->nodes[c->idx].str);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	uint32_t mcount;
	uint32_t *match = tmpl_filter_arity(s, c->tdecls, c->tcount, c->exp_count, &mcount);
	if (!mcount) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "wrong number of template arguments for the initializer of class '%s'", type_display_name(c->cls));
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (mcount == 1) {
		uint32_t inst = tmpl_run_explicit(s, match[0], c->exp, c->exp_count, c->idx);
		if (inst == NO_NODE) {
			s->ast->nodes[c->idx].data_type = TYPE_ERROR;
			return 4;
		}
		CandPick pick;
		if (tmpl_score_decl(s, inst, &c->sh, 1, &pick)) {
			pick.sym = s->ast->nodes[inst].sym;
			install_pre_args(s, &c->sh, &pick);
		}
		*c->chosen = inst;
		return 1;
	}
	return init_multi_explicit(c, match, mcount);
}

static int init_concrete (InitResolve *c, const CandList *concrete)
{
	Sema *s = c->s;
	CandPick pick;

	if (!concrete->count) return 0;
	int kind = pick_method_candidate(s, concrete, &c->sh, 1, &pick);
	if (kind == 1) {
		*c->chosen = pick.decl;
		install_pre_args(s, &c->sh, &pick);
		return 1;
	}
	if (kind == 2) return 3;
	return 0;
}

static int init_single (InitResolve *c, uint32_t tdecl)
{
	Sema *s = c->s;
	TmplEval ev;
	int missing = -1;
	int r = tmpl_eval_candidate(s, tdecl, &c->sh, NULL, 0, 1, &ev, &missing);

	if (r == 2) {
		tmpl_report_constraint_fail(s, &ev, c->idx);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (r == 3) {
		tmpl_report_infer_fail(s, ev.decl, missing, c->idx);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (r == 1) {
		uint32_t inst = tmpl_instantiate_pick(s, c->idx, &c->sh, &ev);
		if (inst == NO_NODE) return 4;
		*c->chosen = inst;
		return 1;
	}
	if (ev.shape_fail) {
		const char *cn = type_display_name(c->cls);
		tmpl_report_shape_error(s, &ev, c->idx, cn, (uint16_t)strlen(cn));
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (ev.args) {
		uint32_t inst = tmpl_instantiate(s, tdecl, ev.args, ev.nargs, c->idx);
		if (inst == NO_NODE) {
			s->ast->nodes[c->idx].data_type = TYPE_ERROR;
			return 4;
		}
		*c->chosen = inst;
		return 1;
	}
	return 2;
}

static int init_multi (InitResolve *c)
{
	Sema *s = c->s;
	TmplEval best, fc, fi;
	uint32_t ties;
	int missing;
	int r = tmpl_select_eval(s, &c->sh, c->tdecls, c->tcount, NULL, 0, 1, &best, &fc, &fi, &missing, &ties);

	(void)fc;
	(void)fi;
	(void)missing;
	if (r == 0) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + c->idx), "no overload of the initializer of class '%s' matches the arguments", type_display_name(c->cls));
		CandDiag d = { s, &c->sh, NULL, 0, 1 };

		report_candidate_list(&d, c->all);
		s->ast->nodes[c->idx].data_type = TYPE_ERROR;
		return 4;
	}
	if (r == 2) return 3;
	uint32_t inst = tmpl_instantiate_pick(s, c->idx, &c->sh, &best);
	if (inst == NO_NODE) return 4;
	*c->chosen = inst;
	return 1;
}

int sema_resolve_init (Sema *s, uint32_t idx, TypeId cls, uint32_t *chosen)
{
	CandList all = {0};
	CandList concrete = {0};

	collect_class_inits(s, cls, &all);
	if (!all.count) return 0;
	uint32_t *tdecls = arena_alloc(s->arena, sizeof(uint32_t) * (all.count + 1u));
	uint32_t tcount = tmpl_collect(s, &all, tdecls);
	tmpl_collect_concrete(s, &all, &concrete);
	int has_explicit = s->ast->nodes[idx].tmpl != NO_TMPL;

	if (!has_explicit && !tcount && concrete.count <= 1) return 0;
	InitResolve c = { .s = s, .all = &all, .idx = idx, .cls = cls, .chosen = chosen, .use = idx, .tdecls = tdecls, .tcount = tcount };

	shape_fill(s, idx, &c.sh);
	if (has_explicit) return init_explicit(&c);
	int r = init_concrete(&c, &concrete);
	if (r) return r;
	if (tcount == 1 && concrete.count == 0) return init_single(&c, tdecls[0]);
	return init_multi(&c);
}

void sema_report_op_overload (Sema *s, uint32_t idx, uint8_t op, int kind)
{
	if (kind == 2)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "no overload of operator '%s' matches the arguments", op_spelling(op));
	else error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "ambiguous call to overloaded operator '%s'", op_spelling(op));
}

void sema_report_init_overload (Sema *s, uint32_t idx, TypeId cls, int kind)
{
	if (kind == 2)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "no overload of the initializer of class '%s' matches" " the arguments", type_display_name(cls));
	else error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "ambiguous call to the overloaded initializer of class '%s'", type_display_name(cls));
}
