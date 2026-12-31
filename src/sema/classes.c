#include "sema/common.h"
#include "sema/expr_internal.h"
#include "sema/tmpl.h"

#include <stdio.h>
#include <string.h>

uint32_t class_decl_node (Sema *s, TypeId cls)
{
	if (type_kind(cls) != TK_CLASS) return NO_NODE;

	uint32_t decl = types[cls].decl;

	if (decl >= s->ast->count || s->ast->nodes[decl].type != NODE_CLASS_DEC)
		return NO_NODE;
	return decl;
}

uint32_t class_fn_has_self (Sema *s, uint32_t fn_idx)
{
	uint32_t args = s->ast->nodes[fn_idx].child;
	uint32_t first = s->ast->nodes[args].child;

	return first != NO_NODE && (s->ast->nodes[first].flags & NODE_FLAG_SELF);
}

TypeId class_parent_of (TypeId cls)
{
	if (cls == TYPE_ERROR || cls >= type_count) return TYPE_ERROR;
	TypeId parent = type_canon(type_unconst_of(types[cls].parent));

	if (parent == 0 || parent >= type_count || type_kind(parent) != TK_CLASS)
		return TYPE_ERROR;
	return parent;
}

int class_method_sig_equal (Sema *s, uint32_t a, uint32_t b)
{
	if (is_tmpl_decl(s, a) || is_tmpl_decl(s, b)) {
		if (!is_tmpl_decl(s, a) || !is_tmpl_decl(s, b)) return 0;
		return tmpl_decls_equal(s, a, b);
	}
	ASTNode *fa = s->ast->nodes + a;
	ASTNode *fb = s->ast->nodes + b;
	uint32_t aa = fa->child;
	uint32_t ab = fb->child;
	uint16_t mask = NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED;

	if ((s->ast->nodes[aa].flags & mask) != (s->ast->nodes[ab].flags & mask))
		return 0;
	uint32_t pa = s->ast->nodes[aa].child;
	uint32_t pb = s->ast->nodes[ab].child;
	int sa = pa != NO_NODE && (s->ast->nodes[pa].flags & NODE_FLAG_SELF);
	int sb = pb != NO_NODE && (s->ast->nodes[pb].flags & NODE_FLAG_SELF);

	if (sa != sb) return 0;
	if (sa) {
		pa = s->ast->nodes[pa].next_bro;
		pb = s->ast->nodes[pb].next_bro;
	}
	while (pa != NO_NODE && pb != NO_NODE) {
		ASTNode *x = s->ast->nodes + pa;
		ASTNode *y = s->ast->nodes + pb;

		if ((x->flags & NODE_FLAG_REF_LOWERED) != (y->flags & NODE_FLAG_REF_LOWERED))
			return 0;
		if (type_unconst_of(x->data_type) != type_unconst_of(y->data_type))
			return 0;
		pa = x->next_bro;
		pb = y->next_bro;
	}
	return pa == NO_NODE && pb == NO_NODE;
}

uint32_t class_method_node_at (Sema *s, TypeId cls, const char *name, uint16_t len, uint32_t after)
{
	uint32_t decl = class_decl_node(s, cls);

	if (decl == NO_NODE) return NO_NODE;
	uint32_t m = after == NO_NODE ? s->ast->nodes[decl].child : s->ast->nodes[after].next_bro;
	for (; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC || !(fn->flags & NODE_FLAG_METHOD)) continue;
		if (fn->op != OP_NONE) continue;
		if (fn->sym == NO_SYMBOL) continue;
		if (fn->len == len && memcmp(fn->str, name, len) == 0) return m;
	}
	if (after != NO_NODE) return NO_NODE;
	TypeId parent = class_parent_of(cls);

	return parent == TYPE_ERROR ? NO_NODE
			: class_method_node_at(s, parent, name, len, NO_NODE);
}

uint32_t class_op_node (Sema *s, TypeId cls, uint8_t op)
{
	uint32_t decl = class_decl_node(s, cls);

	if (decl == NO_NODE) return NO_NODE;
	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC || fn->op != op) continue;
		if (fn->sym != NO_SYMBOL) return m;
	}
	TypeId parent = class_parent_of(cls);

	return parent == TYPE_ERROR ? NO_NODE : class_op_node(s, parent, op);
}

uint32_t class_init_node (Sema *s, TypeId cls)
{
	uint32_t decl = class_decl_node(s, cls);

	if (decl == NO_NODE) return NO_NODE;
	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_INIT)
				&& fn->sym != NO_SYMBOL)
			return m;
	}
	TypeId parent = class_parent_of(cls);

	return parent == TYPE_ERROR ? NO_NODE : class_init_node(s, parent);
}

uint32_t class_destroy_node (Sema *s, TypeId cls)
{
	uint32_t decl = class_decl_node(s, cls);

	if (decl == NO_NODE) return NO_NODE;
	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_DESTROY)
				&& fn->sym != NO_SYMBOL)
			return m;
	}
	TypeId parent = class_parent_of(cls);

	return parent == TYPE_ERROR ? NO_NODE : class_destroy_node(s, parent);
}

int reject_special_call (Sema *s, uint32_t use, uint32_t sym)
{
	if (sym == NO_SYMBOL) return 0;

	Symbol *fn = s->table.symbols + sym;

	if (fn->kind != SYMBOL_FN || fn->decl == NO_NODE) return 0;
	uint16_t flags = s->ast->nodes[fn->decl].flags;

	if (flags & NODE_FLAG_INIT) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
				"the initializer of class '%s' cannot be called directly;"
				" use '%s(...)'", type_display_name(fn->owner), type_display_name(fn->owner));
	} else if (flags & NODE_FLAG_DESTROY) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
				"the destructor of class '%s' cannot be called directly;"
				" use 'drop', 'delete' or 'reset'", type_display_name(fn->owner));
	} else return 0;
	s->ast->nodes[use].data_type = TYPE_ERROR;
	return 1;
}

void check_method_visibility (Sema *s, uint32_t sym, uint32_t use)
{
	Symbol *fn = s->table.symbols + sym;
	ASTNode *decl = s->ast->nodes + fn->decl;

	if (!(decl->flags & NODE_FLAG_METHOD)) return;
	if (!(decl->flags & NODE_FLAG_PRIV)) return;
	if (s->curr_class == fn->owner) return;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
			"method '%s::%.*s' is private",
			type_display_name(fn->owner), (int)decl->len, decl->str);
}

static void mark_class_self (Sema *s, uint32_t fn_idx, TypeId owner)
{
	uint32_t args = s->ast->nodes[fn_idx].child;
	uint32_t p = s->ast->nodes[args].child;
	int first = 1;

	s->ast->nodes[fn_idx].flags |= NODE_FLAG_METHOD;
	while (p != NO_NODE) {
		ASTNode *param = s->ast->nodes + p;

		if (param->flags & NODE_FLAG_SELF) {
			if (!first) error_report(s->err, ERR_ERROR, node_loc(param),
					"'self' must be the first parameter of a method");
			else if (param->child != NO_NODE)
				error_report(s->err, ERR_ERROR, node_loc(param),
						"'self' cannot have a default value");
			if (first) {
				TypeId ptr = type_ptr_to(owner);

				param->type_node = NO_TYPE_NODE;
				param->data_type = ptr;
				if (ptr == TYPE_ERROR)
					error_report(s->err, ERR_ERROR, node_loc(param),
							"too many types");
			}
		}
		first = 0;
		p = s->ast->nodes[p].next_bro;
	}
}

static inline int fn_named (ASTNode *fn, const char *name, uint16_t len)
{
	return fn->len == len && memcmp(fn->str, name, len) == 0;
}

static int reject_normal_special (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	Type *ct = types + owner;

	if (fn_named(fn, "init", 4)) {
		if (fn->flags & NODE_FLAG_PRIV)
			error_report(s->err, ERR_ERROR, node_loc(fn),
					"an initializer cannot be private");
		else error_report(s->err, ERR_ERROR, node_loc(fn),
					"the initializer of class '%s' must be declared as"
					" 'init (self, ...)' without 'fn'", ct->name);
	} else if (fn_named(fn, "destroy", 7)) {
		if (fn->flags & NODE_FLAG_PRIV)
			error_report(s->err, ERR_ERROR, node_loc(fn),
					"a destructor cannot be private");
		else error_report(s->err, ERR_ERROR, node_loc(fn),
					"the destructor of class '%s' must be declared as"
					" 'destroy (self) { ... }' without 'fn'", ct->name);
	}
	else if (fn->len == ct->len && memcmp(fn->str, ct->name, ct->len) == 0)
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a method cannot have the same name as its class");
	else return 0;
	return 1;
}

static int class_init_same_signature (Sema *s, TypeId owner, uint32_t fn_idx)
{
	uint32_t decl = class_decl_node(s, owner);

	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE && m != fn_idx;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC || !(fn->flags & NODE_FLAG_INIT)) continue;
		if (fn->sym == NO_SYMBOL) continue;
		if (fn_signatures_equal(s, m, fn_idx)) return 1;
	}
	return 0;
}

static int class_has_destroy_before (Sema *s, TypeId owner, uint32_t fn_idx)
{
	uint32_t decl = class_decl_node(s, owner);

	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE && m != fn_idx;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_DESTROY)) return 1;
	}
	return 0;
}

static int destroy_params_ok (Sema *s, uint32_t fn_idx)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	uint32_t args = fn->child;
	uint32_t first = s->ast->nodes[args].child;

	if (first == NO_NODE) return 1;
	if (!(s->ast->nodes[first].flags & NODE_FLAG_SELF)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a destructor must take 'self' as its first parameter or no parameters");
		return 0;
	}
	if (s->ast->nodes[first].next_bro != NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a destructor cannot take parameters other than 'self'");
		return 0;
	}
	if (s->ast->nodes[args].flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a destructor cannot be variadic");
		return 0;
	}
	return 1;
}

int self_return_decl (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	uint32_t first = s->ast->nodes[fn->child].child;

	if (fn->op != OP_NONE || (fn->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
		return 0;
	if (first == NO_NODE || !(s->ast->nodes[first].flags & NODE_FLAG_SELF))
		return 0;
	return type_ptr_to(owner) != TYPE_ERROR;
}

int method_returns_self (Sema *s)
{
	if (s->curr_class == TYPE_ERROR || s->curr_fn == NO_SYMBOL) return 0;
	Symbol *fn = s->table.symbols + s->curr_fn;
	if (fn->kind != SYMBOL_FN || fn->decl == NO_NODE) return 0;
	if (fn->owner != s->curr_class) return 0;
	if (!self_return_decl(s, fn->decl, s->curr_class)) return 0;
	uint32_t ret = s->ast->nodes[s->ast->nodes[fn->decl].child].next_bro;

	return s->ast->nodes[ret].data_type == type_ptr_to(s->curr_class)
			&& s->ast->nodes[ret].child == NO_NODE;
}

uint32_t make_self_id (Sema *s, uint32_t use)
{
	ASTNode raw = {0};
	raw.str = "self";
	raw.len = 4;
	raw.line = s->ast->nodes[use].line;
	raw.col = s->ast->nodes[use].col;
	uint32_t id = sema_make_id(s, &raw);
	s->ast->nodes[id].child = NO_NODE;
	s->ast->nodes[id].next_bro = NO_NODE;
	s->ast->nodes[id].data_type = type_ptr_to(s->curr_class);
	return id;
}

static uint32_t current_self_param (Sema *s)
{
	if (s->curr_fn == NO_SYMBOL) return NO_NODE;
	Symbol *fn = s->table.symbols + s->curr_fn;

	if (fn->decl == NO_NODE) return NO_NODE;
	uint32_t args = s->ast->nodes[fn->decl].child;
	uint32_t p = s->ast->nodes[args].child;

	if (p == NO_NODE || !(s->ast->nodes[p].flags & NODE_FLAG_SELF)
			|| s->ast->nodes[p].sym == NO_SYMBOL) return NO_NODE;
	return p;
}

static uint32_t make_bound_self_id (Sema *s, uint32_t use, uint32_t param)
{
	ASTNode raw = {0};

	raw.type = NODE_ID;
	raw.str = "self";
	raw.len = 4;
	raw.line = s->ast->nodes[use].line;
	raw.col = s->ast->nodes[use].col;
	raw.sym = s->ast->nodes[param].sym;
	raw.child = NO_NODE;
	raw.next_bro = NO_NODE;
	raw.type_node = NO_TYPE_NODE;
	raw.data_type = s->ast->nodes[param].data_type;
	uint32_t id = sema_new_node(s, &raw);

	s->table.symbols[raw.sym].read = 1;
	return id;
}

static uint32_t make_super_self_ptr (Sema *s, uint32_t use, TypeId target)
{
	uint32_t param = current_self_param(s);
	TypeId ptr = type_ptr_to(target);

	if (param == NO_NODE || ptr == TYPE_ERROR) return NO_NODE;
	uint32_t self = make_bound_self_id(s, use, param);
	int ok;
	uint32_t cast = force_cast(s, self, s->ast->nodes[self].data_type, ptr, &ok);

	if (!ok) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
				"cannot convert 'self' to '%s'", type_display_name(ptr));
		return NO_NODE;
	}
	return cast;
}

TypeId check_super_expr (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	TypeId parent = class_parent_of(s->curr_class);

	if (s->curr_class == TYPE_ERROR) return TYPE_ERROR;
	if (parent == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'super' is only available in a derived class");
		n->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	if (current_self_param(s) == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'super' is only available in a method with 'self'");
		n->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	uint32_t self = make_super_self_ptr(s, idx, parent);

	if (self == NO_NODE) {
		n->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	n = s->ast->nodes + idx;
	n->type = NODE_CAST;
	n->child = self;
	n->sym = NO_SYMBOL;
	n->type_node = NO_TYPE_NODE;
	n->op = 0;
	n->flags = 0;
	n->vslot = 0;
	n->data_type = type_ptr_to(parent);
	return n->data_type;
}

static int super_call_context (Sema *s, uint32_t idx, TypeId *parent)
{
	ASTNode *n = s->ast->nodes + idx;

	if (s->in_defer) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'super(...)' inside a 'defer' body does not count as the base initializer call");
		return 0;
	}
	if (s->curr_class == TYPE_ERROR || s->curr_fn == NO_SYMBOL) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'super(...)' is not allowed here");
		return 0;
	}
	uint32_t fn_decl = s->table.symbols[s->curr_fn].decl;

	if (!(s->ast->nodes[fn_decl].flags & NODE_FLAG_INIT)) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'super(...)' is only valid inside an initializer");
		return 0;
	}
	*parent = class_parent_of(s->curr_class);
	if (*parent == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'super(...)' is only available in a derived class");
		return 0;
	}
	if (current_self_param(s) == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'super(...)' requires a method with 'self'");
		return 0;
	}
	return 1;
}

static int base_init_requires_args (Sema *s, uint32_t init)
{
	uint32_t args = s->ast->nodes[init].child;
	uint32_t p = s->ast->nodes[args].child;
	int typed = (s->ast->nodes[args].flags & NODE_FLAG_VARARG_TYPED) != 0;

	if (p != NO_NODE && (s->ast->nodes[p].flags & NODE_FLAG_SELF))
		p = s->ast->nodes[p].next_bro;
	for (; p != NO_NODE; p = s->ast->nodes[p].next_bro) {
		if (typed && s->ast->nodes[p].next_bro == NO_NODE) break;
		if (s->ast->nodes[p].child == NO_NODE) return 1;
	}
	return 0;
}

static void report_super_required (Sema *s, uint32_t idx, TypeId parent)
{
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"the initializer of class '%s' must call 'super(...)' because"
			" the initializer of '%s' requires arguments",
			type_display_name(s->curr_class), type_display_name(parent));
}

static int resolve_super_init (Sema *s, uint32_t idx, TypeId parent,
		uint32_t *out, int *picked_out)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t init = class_init_node(s, parent);

	if (init == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(n), "base class '%s' has no initializer", type_display_name(parent));
		return 0;
	}
	if (n->virt && base_init_requires_args(s, init)) {
		report_super_required(s, idx, parent);
		return 0;
	}
	uint32_t chosen = init;
	int picked = sema_resolve_init(s, idx, parent, &chosen);

	n = s->ast->nodes + idx;
	if (picked == 4) return 0;
	if (picked >= 2) {
		if (n->virt) report_super_required(s, idx, parent);
		else sema_report_init_overload(s, idx, parent, picked);
		return 0;
	}
	if (n->virt && base_init_requires_args(s, chosen)) {
		report_super_required(s, idx, parent);
		if (picked == 1) sema_pre_args_clear(s);
		return 0;
	}
	*out = chosen;
	*picked_out = picked;
	return 1;
}

static TypeId link_super_call (Sema *s, uint32_t idx, uint32_t chosen, int picked)
{
	uint32_t sym = s->ast->nodes[chosen].sym;
	TypeId owner = (TypeId)s->table.symbols[sym].owner;
	uint32_t recv = make_super_self_ptr(s, idx, owner);

	if (recv == NO_NODE) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		if (picked == 1) sema_pre_args_clear(s);
		return TYPE_ERROR;
	}
	uint32_t args = s->ast->nodes[idx].child;

	s->ast->nodes[recv].next_bro = args;
	ASTNode *n = s->ast->nodes + idx;

	n->child = recv;
	n->flags &= ~NODE_FLAG_INDIRECT;
	n->sym = sym;
	n->op = 0;
	n->vslot = 0;
	n->data_type = TYPE_VOID;
	if (sym != s->curr_fn) s->table.symbols[sym].read = 1;
	check_call_args(s, idx, chosen);
	if (picked == 1) sema_pre_args_clear(s);
	return TYPE_VOID;
}

TypeId check_super_call (Sema *s, uint32_t idx)
{
	TypeId parent;
	uint32_t chosen;
	int picked;

	if (!super_call_context(s, idx, &parent)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	if (!resolve_super_init(s, idx, parent, &chosen, &picked)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	return link_super_call(s, idx, chosen, picked);
}

static int body_has_super_call (Sema *s, uint32_t idx)
{
	if (idx == NO_NODE) return 0;
	ASTNode *n = s->ast->nodes + idx;

	if (n->type == NODE_FN_CALL && !(n->flags & NODE_FLAG_INDIRECT)
			&& n->str && n->len == 5 && memcmp(n->str, "super", 5) == 0)
		return 1;
	for (uint32_t c = n->child; c != NO_NODE; c = s->ast->nodes[c].next_bro)
		if (body_has_super_call(s, c)) return 1;
	return 0;
}

static int body_has_defer_super (Sema *s, uint32_t idx, int in_defer)
{
	if (idx == NO_NODE) return 0;
	ASTNode *n = s->ast->nodes + idx;

	if (in_defer && n->type == NODE_FN_CALL && !(n->flags & NODE_FLAG_INDIRECT)
			&& n->str && n->len == 5 && memcmp(n->str, "super", 5) == 0)
		return 1;
	if (n->type == NODE_DEFER && body_has_defer_super(s, (uint32_t)n->u64, 1))
		return 1;
	for (uint32_t c = n->child; c != NO_NODE; c = s->ast->nodes[c].next_bro)
		if (body_has_defer_super(s, c, in_defer)) return 1;
	return 0;
}

static uint32_t make_super_call_node (Sema *s, uint32_t fn_idx, uint32_t body)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	ASTNode raw = {0};

	raw.type = NODE_FN_CALL;
	raw.str = "super";
	raw.len = 5;
	raw.child = NO_NODE;
	raw.next_bro = s->ast->nodes[body].child;
	raw.line = fn->line;
	raw.col = fn->col;
	raw.sym = NO_SYMBOL;
	raw.type_node = NO_TYPE_NODE;
	raw.data_type = TYPE_ERROR;
	raw.virt = 1;
	return sema_new_node(s, &raw);
}

void maybe_inject_base_init (Sema *s, uint32_t fn_idx)
{
	ASTNode *fn = s->ast->nodes + fn_idx;

	if (!(fn->flags & NODE_FLAG_INIT) || (fn->flags & NODE_FLAG_IMPORTED))
		return;
	TypeId parent = class_parent_of(s->curr_class);

	if (parent == TYPE_ERROR || class_init_node(s, parent) == NO_NODE) return;
	uint32_t args = fn->child;
	uint32_t ret = s->ast->nodes[args].next_bro;
	uint32_t body = s->ast->nodes[ret].next_bro;

	if (body == NO_NODE || s->ast->nodes[body].type != NODE_BLOCK) return;
	if (stmt_may_repeat_super(s, body)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "the initializer of class '%s' calls 'super(...)' more than once on some path", type_display_name(s->curr_class));
		return;
	}
	if (stmt_guarantees(s, body, 1)) return;
	if (body_has_super_call(s, body)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "the initializer of class '%s' must call 'super(...)' on every path", type_display_name(s->curr_class));
		return;
	}
	if (body_has_defer_super(s, body, 0)) return;
	uint32_t call = make_super_call_node(s, fn_idx, body);

	s->ast->nodes[body].child = call;
}

void check_destroy_self (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;

	if (!(fn->flags & NODE_FLAG_DESTROY)) return;
	TypeId parent = class_parent_of(owner);

	if (parent == TYPE_ERROR) return;
	uint32_t base_destroy = class_destroy_node(s, parent);

	if (base_destroy == NO_NODE || !class_fn_has_self(s, base_destroy)) return;
	if (!class_fn_has_self(s, fn_idx))
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"destructor of class '%s' needs 'self' to destroy base class '%s'",
				type_display_name(owner), type_display_name(parent));
}

static uint32_t find_base_virtual (Sema *s, TypeId cls, uint32_t fn_idx, uint16_t *slot, TypeId *owner_out)
{
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) return NO_NODE;
		ASTNode *cur = s->ast->nodes + fn_idx;
		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;

			if (fn->type != NODE_FN_DEC || !fn->vslot || fn->op != OP_NONE)
				continue;
			if (fn->tmpl != NO_TMPL) continue;
			if (fn->len != cur->len || memcmp(fn->str, cur->str, cur->len)) continue;
			if (!class_method_sig_equal(s, m, fn_idx)) continue;
			*slot = fn->vslot;
			*owner_out = cls;
			return m;
		}
		cls = class_parent_of(cls);
	}
	return NO_NODE;
}

static void prepare_class_self (Sema *s, uint32_t fn_idx, TypeId owner)
{
	uint32_t args = s->ast->nodes[fn_idx].child;
	uint32_t p = s->ast->nodes[args].child;
	int first = 1;

	s->ast->nodes[fn_idx].flags |= NODE_FLAG_METHOD;
	while (p != NO_NODE) {
		ASTNode *param = s->ast->nodes + p;

		if (param->flags & NODE_FLAG_SELF) {
			if (first) {
				TypeId ptr = type_ptr_to(owner);

				param->type_node = NO_TYPE_NODE;
				param->data_type = ptr;
			}
		}
		first = 0;
		p = s->ast->nodes[p].next_bro;
	}
}

static int virtual_form_ok (Sema *s, ASTNode *fn, uint32_t fn_idx)
{
	if (!fn->virt) return 1;
	if (fn->op != OP_NONE || (fn->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY))
			|| !class_fn_has_self(s, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a virtual method must be a normal method with 'self' as its first parameter");
		return 0;
	}
	return 1;
}

static int virtual_private_ok (Sema *s, ASTNode *fn, uint32_t match)
{
	if (match != NO_NODE && (fn->flags & NODE_FLAG_PRIV)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a method overriding a virtual method cannot be private");
		return 0;
	}
	if (fn->virt && (fn->flags & NODE_FLAG_PRIV)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a virtual method cannot be private");
		return 0;
	}
	return 1;
}

static int virtual_params_ok (Sema *s, ASTNode *fn)
{
	uint32_t args = fn->child;

	if (s->ast->nodes[args].flags & NODE_FLAG_VARARG_TYPED) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a virtual method cannot have typed variadic parameters");
		return 0;
	}
	for (uint32_t p = s->ast->nodes[args].child; p != NO_NODE;
			p = s->ast->nodes[p].next_bro) {
		if (s->ast->nodes[p].child == NO_NODE) continue;
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"a virtual method cannot have default arguments");
		return 0;
	}
	return 1;
}

static int virtual_return_ok (Sema *s, ASTNode *fn, uint32_t match, uint32_t fn_idx, TypeId base_owner, TypeId owner)
{
	uint32_t ra = s->ast->nodes[s->ast->nodes[match].child].next_bro;
	uint32_t rb = s->ast->nodes[s->ast->nodes[fn_idx].child].next_bro;
	TypeId ta = type_unconst_of(s->ast->nodes[ra].data_type);
	TypeId tb = type_unconst_of(s->ast->nodes[rb].data_type);
	int sa = self_return_decl(s, match, base_owner)
			&& ta == TYPE_VOID && s->ast->nodes[ra].child == NO_NODE;
	int sb = self_return_decl(s, fn_idx, owner)
			&& tb == TYPE_VOID && s->ast->nodes[rb].child == NO_NODE;

	if (sa && sb) return 1;
	if (sa) ta = type_ptr_to(base_owner);
	if (sb) tb = type_ptr_to(owner);
	if (ta == tb) return 1;
	error_report(s->err, ERR_ERROR, node_loc(fn),
			"virtual method '%.*s' has a different return type from"
			" the base method it overrides", (int)fn->len, fn->str);
	return 0;
}

static uint16_t assign_virtual_slot (Sema *s, TypeId owner, uint32_t fn_idx)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	TypeId parent = class_parent_of(owner);
	TypeId base_owner = TYPE_ERROR;
	uint16_t base_slot = 0;
	uint32_t match = find_base_virtual(s, parent, fn_idx, &base_slot, &base_owner);

	if (!virtual_form_ok(s, fn, fn_idx)) return 0;
	if (!virtual_private_ok(s, fn, match)) return 0;
	if ((fn->virt || match != NO_NODE) && !virtual_params_ok(s, fn)) return 0;
	if (match != NO_NODE) {
		if (!virtual_return_ok(s, fn, match, fn_idx, base_owner, owner)) return 0;
		fn->vslot = base_slot;
		return base_slot;
	}
	if (!fn->virt) return 0;
	if (types[owner].vtable_count == UINT16_MAX) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "too many virtual methods");
		return 0;
	}
	types[owner].vtable_count++;
	fn->vslot = types[owner].vtable_count;
	return fn->vslot;
}

static void prepare_class_methods_one (Sema *s, uint32_t idx, uint8_t *state)
{
	ASTNode *cls = s->ast->nodes + idx;

	if (cls->type != NODE_CLASS_DEC || cls->sym == NO_SYMBOL) return;
	TypeId owner = s->table.symbols[cls->sym].type;

	if (owner == TYPE_ERROR || owner >= type_count) return;
	if (state[owner] == 2) return;
	if (state[owner] == 1) return;
	state[owner] = 1;
	TypeId parent = class_parent_of(owner);

	if (parent != TYPE_ERROR && types[parent].decl < s->ast->count)
		prepare_class_methods_one(s, types[parent].decl, state);
	types[owner].vtable_count = parent == TYPE_ERROR ? 0 : types[parent].vtable_count;
	for (uint32_t m = cls->child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC) continue;
		prepare_class_self(s, m, owner);
		if (fn->tmpl == NO_TMPL) resolve_fn_types(s, m);
	}
	for (uint32_t m = cls->child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC) continue;
		fn->vslot = 0;
		if (fn->tmpl != NO_TMPL) continue;
		assign_virtual_slot(s, owner, m);
	}
	state[owner] = 2;
}

void sema_prepare_class_methods (Sema *s)
{
	uint8_t *state = arena_alloc(s->arena, type_count + 1u);

	memset(state, 0, type_count + 1u);
	for (uint32_t idx = s->ast->nodes[0].child; idx != NO_NODE;
			idx = s->ast->nodes[idx].next_bro) {
		if (s->ast->nodes[idx].type != NODE_CLASS_DEC) continue;
		prepare_class_methods_one(s, idx, state);
	}
}

static void register_class_method (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	Type *ct = types + owner;
	uint32_t ret = s->ast->nodes[fn->child].next_bro;
	size_t cap = (size_t)ct->len + (size_t)fn->len + 3;
	char *qname = arena_alloc(s->arena, cap);
	int qlen = snprintf(qname, cap, "%.*s::%.*s", (int)ct->len, ct->name,
			(int)fn->len, fn->str);

	if (self_return_decl(s, fn_idx, owner)
			&& s->ast->nodes[ret].data_type == TYPE_VOID
			&& s->ast->nodes[ret].child == NO_NODE) {
		s->ast->nodes[ret].type_node = NO_TYPE_NODE;
		s->ast->nodes[ret].data_type = type_ptr_to(owner);
	}

	if (qlen < 0 || qlen > UINT16_MAX) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "method name is too long");
		return;
	}
	uint32_t sym = sema_declare_named(s, fn_idx, qname, (uint16_t)qlen,
			SYMBOL_FN, s->ast->nodes[ret].data_type);
	Symbol *method = s->table.symbols + sym;

	method->owner = owner;
	method->link = sema_import_link(s, fn_idx);
	method->fn_type = build_fn_value(s, fn_idx);
	if (fn->vslot) s->table.symbols[sym].read = 1;
	if (find_field(owner, fn->str, fn->len))
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"class '%s' already has a field named '%.*s'",
				ct->name, (int)fn->len, fn->str);
}

static uint32_t fn_param_count (Sema *s, uint32_t fn_idx)
{
	uint32_t count = 0;
	uint32_t args = s->ast->nodes[fn_idx].child;

	for (uint32_t p = s->ast->nodes[args].child; p != NO_NODE;
			p = s->ast->nodes[p].next_bro)
		count++;
	return count;
}

static int class_op_same_signature (Sema *s, TypeId owner, uint32_t fn_idx, uint8_t op)
{
	uint32_t decl = class_decl_node(s, owner);

	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE && m != fn_idx;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC || fn->op != op) continue;
		if (fn->sym == NO_SYMBOL) continue;
		if (fn_signatures_equal(s, m, fn_idx)) return 1;
	}
	return 0;
}

int unary_canon (uint8_t op)
{
	int unary = op == OP_NEG || op == OP_NOT || op == OP_BNOT;

	unary |= op == OP_INC || op == OP_DEC;
	return unary;
}

static int op_params_ok (Sema *s, uint32_t fn_idx)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	uint32_t args = fn->child;
	uint32_t count = fn_param_count(s, fn_idx);
	uint32_t want = unary_canon(fn->op) ? 1 : 2;
	int ok = 1;

	if (fn->op == OP_INDEX && count < 2) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"operator '[]' needs at least one index parameter");
		ok = 0;
	} else if (fn->op != OP_INDEX && count != want) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				want == 1 ? "unary operator '%s' takes only 'self'"
				: "operator '%s' takes 'self' and one operand",
				op_spelling(fn->op));
		ok = 0;
	}

	if (s->ast->nodes[args].flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"an operator cannot be variadic");
		ok = 0;
	}
	uint32_t p = s->ast->nodes[args].child;

	if (p != NO_NODE) p = s->ast->nodes[p].next_bro;
	for (; p != NO_NODE; p = s->ast->nodes[p].next_bro) {
		if (s->ast->nodes[p].child != NO_NODE) {
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + p),
					"operator parameters cannot have default values");
			ok = 0;
			break;
		}
	}
	return ok;
}

static int op_index_types_ok (Sema *s, uint32_t fn_idx)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	uint32_t args = fn->child;
	uint32_t ret = s->ast->nodes[args].next_bro;
	TypeId rtype = s->ast->nodes[ret].data_type;
	int ok = 1;

	if (type_ptr_repr(rtype) == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"operator '[]' must return a pointer type");
		return 0;
	}
	for (uint32_t p = s->ast->nodes[args].child; p != NO_NODE;
			p = s->ast->nodes[p].next_bro) {
		TypeId pt = s->ast->nodes[p].data_type;
		TypeKind kind = type_kind(type_canon(type_unconst_of(pt)));

		if (pt == TYPE_ERROR || (s->ast->nodes[p].flags & NODE_FLAG_SELF))
			continue;
		if (kind != TK_INT && kind != TK_ENUM) {
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + p),
					"index parameter '%.*s' of operator '[]'"
					" must be an integer type",
					(int)s->ast->nodes[p].len, s->ast->nodes[p].str);
			ok = 0;
		}
	}
	return ok;
}

static int op_assign_types_ok (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	uint32_t first = s->ast->nodes[s->ast->nodes[fn->child].child].next_bro;
	TypeId operand = s->ast->nodes[first].data_type;

	if (operand == TYPE_ERROR || type_canon(type_unconst_of(operand)) == owner)
		return 1;
	error_report(s->err, ERR_ERROR, node_loc(fn),
			"operator '=' of class '%s' must take a value of the class by value",
			type_display_name(owner));
	return 0;
}

static int op_types_ok (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	uint32_t args = fn->child;
	uint32_t ret = s->ast->nodes[args].next_bro;
	TypeId rtype = s->ast->nodes[ret].data_type;
	int ok = 1;

	if (rtype == TYPE_ERROR) return 0;
	if (s->ast->nodes[ret].child != NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"an operator cannot return several values");
		return 0;
	}
	if ((fn->op == OP_NOT || (fn->op >= OP_EQ && fn->op <= OP_GE))
			&& type_canon(type_unconst_of(rtype)) != TYPE_i64) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"operator '%s' must return i64", op_spelling(fn->op));
		ok = 0;
	}
	if (fn->op == OP_ASSIGN) ok = op_assign_types_ok(s, fn_idx, owner) && ok;
	if (fn->op != OP_INDEX) return ok;
	return op_index_types_ok(s, fn_idx) && ok;
}

static void register_op_method (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	Type *ct = types + owner;
	const char *canon = op_canon(fn->op);
	size_t cap = (size_t)ct->len + strlen(canon) + 16;
	char *qname = arena_alloc(s->arena, cap);
	int qlen = snprintf(qname, cap, "%.*s::op$%s", (int)ct->len, ct->name, canon);
	uint32_t ret = s->ast->nodes[fn->child].next_bro;

	if (qlen < 0 || qlen > UINT16_MAX) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "operator name is too long");
		return;
	}
	uint32_t sym = sema_declare_named(s, fn_idx, qname, (uint16_t)qlen,
			SYMBOL_FN, s->ast->nodes[ret].data_type);
	Symbol *method = s->table.symbols + sym;

	method->owner = owner;
	method->link = sema_import_link(s, fn_idx);
	method->fn_type = build_fn_value(s, fn_idx);
}

static void declare_class_op (Sema *s, uint32_t fn_idx, TypeId owner)
{
	uint8_t op = s->ast->nodes[fn_idx].op;

	mark_class_self(s, fn_idx, owner);
	if (!class_fn_has_self(s, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + fn_idx),
				"an operator must take 'self' as its first parameter");
		return;
	}
	if (!op_params_ok(s, fn_idx)) return;
	if (class_op_same_signature(s, owner, fn_idx, op)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + fn_idx),
				"class '%s' already has operator '%s' with the same parameters",
				type_display_name(owner), op_spelling(op));
		return;
	}
	if (!op_types_ok(s, fn_idx, owner)) return;
	register_op_method(s, fn_idx, owner);
}

int check_op_instance_types (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;

	if (fn->type != NODE_FN_DEC || fn->op == OP_NONE) return 1;
	return op_types_ok(s, fn_idx, owner);
}

static void declare_template_op (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	Type *ct = types + owner;
	const char *canon = op_canon(fn->op);
	size_t cap = (size_t)ct->len + strlen(canon) + 16;
	char *qname;
	int qlen;

	mark_class_self(s, fn_idx, owner);
	if (!class_fn_has_self(s, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "an operator must take 'self' as its first parameter");
		return;
	}
	if (!op_params_ok(s, fn_idx)) return;
	if (class_op_same_signature(s, owner, fn_idx, fn->op)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "class '%s' already has operator '%s' with the same parameters", ct->name, op_spelling(fn->op));
		return;
	}
	qname = arena_alloc(s->arena, cap);
	qlen = snprintf(qname, cap, "%.*s::op$%s", (int)ct->len, ct->name, canon);
	if (qlen < 0 || qlen > UINT16_MAX) return;
	tmpl_declare_method(s, fn_idx, owner, qname, (uint16_t)qlen);
}

static void declare_template_method (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	Type *ct = types + owner;
	int is_init = (fn->flags & NODE_FLAG_INIT) != 0;

	if (!tmpl_validate_decl(s, fn_idx, 1, owner)) return;
	if (fn->op != OP_NONE) {
		declare_template_op(s, fn_idx, owner);
		return;
	}
	if (!is_init && reject_normal_special(s, fn_idx, owner)) return;
	mark_class_self(s, fn_idx, owner);
	if (is_init && !class_fn_has_self(s, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "an initializer must take 'self' as its first parameter");
		return;
	}
	if (is_init && class_init_same_signature(s, owner, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "class '%s' already has an initializer with the same parameters", ct->name);
		return;
	}
	if (find_field(owner, fn->str, fn->len)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "class '%s' already has a field named '%.*s'", ct->name, (int)fn->len, fn->str);
		return;
	}
	size_t cap = (size_t)ct->len + (size_t)fn->len + 3;
	char *qname = arena_alloc(s->arena, cap);
	int qlen = snprintf(qname, cap, "%.*s::%.*s", (int)ct->len, ct->name, (int)fn->len, fn->str);

	if (qlen < 0 || qlen > UINT16_MAX) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "method name is too long");
		return;
	}
	tmpl_declare_method(s, fn_idx, owner, qname, (uint16_t)qlen);
}

static void declare_class_method (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	int is_init = (fn->flags & NODE_FLAG_INIT) != 0;
	int is_destroy = (fn->flags & NODE_FLAG_DESTROY) != 0;

	if (fn->tmpl != NO_TMPL) {
		declare_template_method(s, fn_idx, owner);
		return;
	}
	if (fn->op != OP_NONE) {
		declare_class_op(s, fn_idx, owner);
		return;
	}
	if (!is_init && !is_destroy && reject_normal_special(s, fn_idx, owner)) return;
	if ((is_init || is_destroy) && (fn->flags & NODE_FLAG_PRIV))
		error_report(s->err, ERR_ERROR, node_loc(fn), is_init ? "an initializer cannot be private" : "a destructor cannot be private");
	if (is_destroy && class_has_destroy_before(s, owner, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "class '%s' already has a destructor", type_display_name(owner));
		return;
	}

	mark_class_self(s, fn_idx, owner);
	if (is_init && !class_fn_has_self(s, fn_idx))
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + fn_idx), "an initializer must take 'self' as its first parameter");
	if (is_destroy && !destroy_params_ok(s, fn_idx)) return;
	if (is_init && class_init_same_signature(s, owner, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + fn_idx), "class '%s' already has an initializer with the same parameters", type_display_name(owner));
		return;
	}
	register_class_method(s, fn_idx, owner);
}

void decl_class_methods (Sema *s, uint32_t idx)
{
	ASTNode *cls = s->ast->nodes + idx;

	if (cls->sym == NO_SYMBOL) return;
	Symbol *csym = s->table.symbols + cls->sym;
	TypeId owner = csym->type;

	if (owner == TYPE_ERROR || type_kind(owner) != TK_CLASS) return;
	for (uint32_t m = cls->child; m != NO_NODE; m = s->ast->nodes[m].next_bro)
		if (s->ast->nodes[m].type == NODE_FN_DEC)
			declare_class_method(s, m, owner);
}

void check_class_methods (Sema *s, uint32_t idx)
{
	ASTNode *cls = s->ast->nodes + idx;

	if (cls->sym == NO_SYMBOL) return;
	Symbol *csym = s->table.symbols + cls->sym;
	TypeId owner = csym->type;

	if (owner == TYPE_ERROR || type_kind(owner) != TK_CLASS) return;
	TypeId saved = s->curr_class;

	s->curr_class = owner;
	uint32_t m = cls->child;
	while (m != NO_NODE) {
		uint32_t next = s->ast->nodes[m].next_bro;

		if (s->ast->nodes[m].type == NODE_FN_DEC
				&& s->ast->nodes[m].sym != NO_SYMBOL
				&& s->ast->nodes[m].tmpl == NO_TMPL) {
			check_destroy_self(s, m, owner);
			check_fn_dec(s, m);
		}
		m = next;
	}
	s->curr_class = saved;
}

static uint32_t add_raw_node (Sema *s, NodeType type, uint16_t line, uint16_t col)
{
	ASTNode raw = {0};

	raw.type = (uint8_t)type;
	raw.line = line;
	raw.col = col;
	raw.child = NO_NODE;
	raw.next_bro = NO_NODE;
	raw.sym = NO_SYMBOL;
	raw.type_node = NO_TYPE_NODE;
	return sema_new_node(s, &raw);
}

static void append_class_member (Sema *s, uint32_t idx, uint32_t member)
{
	uint32_t *link = &s->ast->nodes[idx].child;

	while (*link != NO_NODE)
		link = &s->ast->nodes[*link].next_bro;
	*link = member;
}

static uint32_t add_destroy_symbol (Sema *s, uint32_t fn, TypeId owner)
{
	char *qname = arena_alloc(s->arena, types[owner].len + 10u);
	int qlen = snprintf(qname, types[owner].len + 10u, "%.*s::destroy", (int)types[owner].len, types[owner].name);
	uint32_t sym = sema_declare_named(s, fn, qname, (uint16_t)qlen,
			SYMBOL_FN, TYPE_VOID);
	s->table.symbols[sym].owner = owner;
	s->table.symbols[sym].fn_type = build_fn_value(s, fn);
	s->table.symbols[sym].read = 1;
	return sym;
}

static uint32_t add_destroy_method (Sema *s, uint32_t cls_idx, TypeId owner)
{
	uint32_t line = s->ast->nodes[cls_idx].line;
	uint32_t col = s->ast->nodes[cls_idx].col;
	uint32_t type = type_ptr_to(owner);
	uint32_t fn = add_raw_node(s, NODE_FN_DEC, (uint16_t)line, (uint16_t)col);
	uint32_t args = add_raw_node(s, NODE_ARGS_DEC, (uint16_t)line, (uint16_t)col);
	uint32_t param = add_raw_node(s, NODE_VAR_DEC, (uint16_t)line, (uint16_t)col);
	uint32_t ret = add_raw_node(s, NODE_RET_DEC, (uint16_t)line, (uint16_t)col);
	uint32_t body = add_raw_node(s, NODE_BLOCK, (uint16_t)line, (uint16_t)col);

	s->ast->nodes[param].str = "self";
	s->ast->nodes[param].len = 4;
	s->ast->nodes[param].flags = NODE_FLAG_SELF;
	s->ast->nodes[param].data_type = type;
	Symbol ps = {0};
	ps.name = "self";
	ps.len = 4;
	ps.line = (uint16_t)line;
	ps.col = (uint16_t)col;
	ps.decl = param;
	ps.depth = 1;
	ps.kind = SYMBOL_PARAM;
	ps.type = type;
	ps.assigned = 1;
	ps.read = 1;
	s->ast->nodes[param].sym = symtab_declare(&s->table, s->arena, &ps);
	s->ast->nodes[args].child = param;
	s->ast->nodes[ret].data_type = TYPE_VOID;
	s->ast->nodes[fn].str = "destroy";
	s->ast->nodes[fn].len = 7;
	s->ast->nodes[fn].flags = NODE_FLAG_DESTROY | NODE_FLAG_METHOD;
	s->ast->nodes[fn].child = args;
	s->ast->nodes[args].next_bro = ret;
	s->ast->nodes[ret].next_bro = body;
	add_destroy_symbol(s, fn, owner);
	append_class_member(s, cls_idx, fn);
	return fn;
}

static int class_has_own_destroy (Sema *s, TypeId cls)
{
	uint32_t decl = class_decl_node(s, cls);

	if (decl == NO_NODE) return 0;
	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_DESTROY)
				&& fn->sym != NO_SYMBOL) return 1;
	}
	return 0;
}

void sema_add_inherited_destroys (Sema *s)
{
	for (uint32_t idx = s->ast->nodes[0].child; idx != NO_NODE;
			idx = s->ast->nodes[idx].next_bro) {
		ASTNode *cls = s->ast->nodes + idx;

		if (cls->type != NODE_CLASS_DEC || cls->sym == NO_SYMBOL) continue;
		if (cls->flags & NODE_FLAG_IMPORTED) continue;
		TypeId owner = s->table.symbols[cls->sym].type;

		if (owner == TYPE_ERROR || type_kind(owner) != TK_CLASS) continue;
		if (class_has_own_destroy(s, owner)) continue;
		TypeId parent = class_parent_of(owner);

		if (parent == TYPE_ERROR || class_destroy_node(s, parent) == NO_NODE) continue;
		add_destroy_method(s, idx, owner);
	}
}
