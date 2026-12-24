#include "sema/common.h"
#include "sema/expr_internal.h"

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
				" use '%s(...)'", types[fn->owner].name, types[fn->owner].name);
	} else if (flags & NODE_FLAG_DESTROY) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
				"the destructor of class '%s' cannot be called directly;"
				" use 'drop', 'delete' or 'reset'", types[fn->owner].name);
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
			"method '%.*s::%.*s' is private", (int)types[fn->owner].len,
			types[fn->owner].name, (int)decl->len, decl->str);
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

static int self_return_decl (Sema *s, uint32_t fn_idx, TypeId owner)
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
				"cannot convert 'self' to '%s'", types[ptr].name);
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

	if (s->curr_class == TYPE_ERROR || s->curr_fn == NO_SYMBOL) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'super(...)' is not allowed here");
		return 0;
	}
	uint32_t fn_decl = s->table.symbols[s->curr_fn].decl;

	if (!(s->ast->nodes[fn_decl].flags & NODE_FLAG_INIT)) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'super(...)' is only valid inside an initializer");
		return 0;
	}
	*parent = class_parent_of(s->curr_class);
	if (*parent == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'super(...)' is only available in a derived class");
		return 0;
	}
	if (current_self_param(s) == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'super(...)' requires a method with 'self'");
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
			types[s->curr_class].name, types[parent].name);
}

static int resolve_super_init (Sema *s, uint32_t idx, TypeId parent,
		uint32_t *out, int *picked_out)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t init = class_init_node(s, parent);

	if (init == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"base class '%s' has no initializer", types[parent].name);
		return 0;
	}
	uint32_t chosen = init;
	int picked = sema_resolve_init(s, idx, parent, &chosen);

	n = s->ast->nodes + idx;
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
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"the initializer of class '%s' calls 'super(...)' more than"
				" once on some path",
				types[s->curr_class].name);
		return;
	}
	if (stmt_guarantees_super(s, body)) return;
	if (body_has_super_call(s, body)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"the initializer of class '%s' must call 'super(...)' on every path",
				types[s->curr_class].name);
		return;
	}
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
	uint32_t call = sema_new_node(s, &raw);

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
				types[owner].name, types[parent].name);
}

static uint32_t find_base_virtual (Sema *s, TypeId cls, uint32_t fn_idx, uint16_t *slot)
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
			if (fn->len != cur->len || memcmp(fn->str, cur->str, cur->len)) continue;
			if (!class_method_sig_equal(s, m, fn_idx)) continue;
			*slot = fn->vslot;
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

static int virtual_return_ok (Sema *s, ASTNode *fn, uint32_t match, uint32_t fn_idx)
{
	uint32_t ra = s->ast->nodes[s->ast->nodes[match].child].next_bro;
	uint32_t rb = s->ast->nodes[s->ast->nodes[fn_idx].child].next_bro;
	TypeId ta = type_unconst_of(s->ast->nodes[ra].data_type);
	TypeId tb = type_unconst_of(s->ast->nodes[rb].data_type);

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
	uint16_t base_slot = 0;
	uint32_t match = find_base_virtual(s, parent, fn_idx, &base_slot);

	if (!virtual_form_ok(s, fn, fn_idx)) return 0;
	if (!virtual_private_ok(s, fn, match)) return 0;
	if ((fn->virt || match != NO_NODE) && !virtual_params_ok(s, fn)) return 0;
	if (match != NO_NODE) {
		if (!virtual_return_ok(s, fn, match, fn_idx)) return 0;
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
		resolve_fn_types(s, m);
	}
	for (uint32_t m = cls->child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type != NODE_FN_DEC) continue;
		fn->vslot = 0;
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
	uint32_t sym = sema_declare(s, fn_idx, SYMBOL_FN, s->ast->nodes[ret].data_type);

	sema_rename_symbol(s, sym, qname, (uint16_t)qlen);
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

static inline int unary_canon (uint8_t op)
{
	return op == OP_NEG || op == OP_NOT || op == OP_BNOT
			|| op == OP_INC || op == OP_DEC;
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
			types[owner].name);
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
	uint32_t sym = sema_declare(s, fn_idx, SYMBOL_FN, s->ast->nodes[ret].data_type);

	sema_rename_symbol(s, sym, qname, (uint16_t)qlen);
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
				types[owner].name, op_spelling(op));
		return;
	}
	if (!op_types_ok(s, fn_idx, owner)) return;
	register_op_method(s, fn_idx, owner);
}

static void declare_class_method (Sema *s, uint32_t fn_idx, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + fn_idx;
	int is_init = (fn->flags & NODE_FLAG_INIT) != 0;
	int is_destroy = (fn->flags & NODE_FLAG_DESTROY) != 0;

	if (fn->op != OP_NONE) {
		declare_class_op(s, fn_idx, owner);
		return;
	}
	if (!is_init && !is_destroy && reject_normal_special(s, fn_idx, owner)) return;
	if ((is_init || is_destroy) && (fn->flags & NODE_FLAG_PRIV))
		error_report(s->err, ERR_ERROR, node_loc(fn),
				is_init ? "an initializer cannot be private"
				: "a destructor cannot be private");
	if (is_destroy && class_has_destroy_before(s, owner, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(fn),
				"class '%s' already has a destructor", types[owner].name);
		return;
	}

	mark_class_self(s, fn_idx, owner);
	if (is_init && !class_fn_has_self(s, fn_idx))
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + fn_idx),
				"an initializer must take 'self' as its first parameter");
	if (is_destroy && !destroy_params_ok(s, fn_idx)) return;
	if (is_init && class_init_same_signature(s, owner, fn_idx)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + fn_idx),
				"class '%s' already has an initializer with the same parameters",
				types[owner].name);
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
				&& s->ast->nodes[m].sym != NO_SYMBOL) {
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
	char *qname = arena_alloc(s->arena, types[owner].len + 10u);
	int qlen = snprintf(qname, types[owner].len + 10u, "%.*s::destroy",
			(int)types[owner].len, types[owner].name);
	uint32_t sym = sema_declare(s, fn, SYMBOL_FN, TYPE_VOID);

	sema_rename_symbol(s, sym, qname, (uint16_t)qlen);
	s->table.symbols[sym].owner = owner;
	s->table.symbols[sym].fn_type = build_fn_value(s, fn);
	s->table.symbols[sym].read = 1;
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

int receiver_is_const (TypeId type)
{
	TypeId value = type_unconst_of(type);

	if (type_kind(value) != TK_PTR) return type_is_const(type);
	return type_is_const(types[value].base);
}

void reject_const_receiver (Sema *s, uint32_t use, TypeId type, const char *what)
{
	if (!receiver_is_const(type)) return;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
			"cannot call a mutating %s on a const class value", what);
	s->ast->nodes[use].data_type = TYPE_ERROR;
}

static TypeId receiver_class (TypeId type)
{
	TypeId value = type_unconst_of(type);

	if (type_kind(value) == TK_CLASS) return value;
	TypeId repr = type_ptr_repr(value);

	if (repr == TYPE_ERROR) return TYPE_ERROR;
	value = type_unconst_of(types[repr].base);
	return type_kind(value) == TK_CLASS ? value : TYPE_ERROR;
}

static uint32_t make_receiver (Sema *s, uint32_t child, TypeId ptr)
{
	ASTNode *c = s->ast->nodes + child;
	ASTNode raw = {0};

	raw.type = NODE_ADDR;
	raw.flags = NODE_FLAG_TEMP_ADDR;
	raw.data_type = ptr;
	raw.line = c->line;
	raw.col = c->col;
	raw.len = 1;
	raw.child = child;
	raw.next_bro = NO_NODE;
	raw.sym = NO_SYMBOL;
	raw.type_node = NO_TYPE_NODE;
	return sema_new_node(s, &raw);
}

static TypeId receiver_class (TypeId type);
static TypeId class_of (TypeId type);

static uint32_t adapt_receiver (Sema *s, uint32_t base, TypeId base_type, TypeId owner)
{
	TypeId recv_cls = receiver_class(base_type);
	TypeId ptr;

	if (recv_cls == TYPE_ERROR) recv_cls = owner;
	ptr = type_ptr_to(recv_cls);
	if (ptr == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + base),
				"too many types");
		return NO_NODE;
	}
	uint32_t recv = make_receiver(s, base, ptr);

	if (recv_cls == owner) return recv;
	TypeId owner_ptr = type_ptr_to(owner);

	if (owner_ptr == TYPE_ERROR) return recv;
	int ok;
	uint32_t cast = force_cast(s, recv, ptr, owner_ptr, &ok);

	return ok ? cast : recv;
}

static TypeId finish_method_call (Sema *s, uint32_t idx, uint32_t sym, uint32_t receiver, uint32_t args)
{
	Symbol *fn = s->table.symbols + sym;

	s->ast->nodes[idx].flags &= ~NODE_FLAG_INDIRECT;
	s->ast->nodes[idx].sym = sym;
	if (receiver != NO_NODE) {
		s->ast->nodes[receiver].next_bro = args;
		s->ast->nodes[idx].child = receiver;
	} else s->ast->nodes[idx].child = args;
	if (sym != s->curr_fn) fn->read = 1;
	check_call_args(s, idx, fn->decl);
	s->ast->nodes[idx].data_type = type_unconst_of(fn->type);
	return s->ast->nodes[idx].data_type;
}

TypeId sema_op_call (Sema *s, uint32_t idx, uint32_t receiver,
		uint32_t args, uint32_t method)
{
	uint32_t sym = s->ast->nodes[method].sym;
	TypeId cls = (TypeId)s->table.symbols[sym].owner;

	reject_const_receiver(s, receiver, s->ast->nodes[receiver].data_type, "operator");
	uint32_t recv = adapt_receiver(s, receiver, s->ast->nodes[receiver].data_type, cls);

	if (recv == NO_NODE) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	const char *spelling = op_spelling(s->ast->nodes[method].op);

	s->ast->nodes[idx].type = NODE_FN_CALL;
	s->ast->nodes[idx].str = (char *)spelling;
	s->ast->nodes[idx].len = (uint16_t)strlen(spelling);
	s->ast->nodes[idx].op = 0;
	TypeId type = finish_method_call(s, idx, sym, recv, args);

	if (s->ast->nodes[method].op == OP_INDEX)
		s->ast->nodes[idx].op = OP_INDEX;
	return type;
}

static TypeId class_of (TypeId type)
{
	TypeId cls = type_canon(type_unconst_of(type));

	return type_kind(cls) == TK_CLASS ? cls : TYPE_ERROR;
}

void check_op_visibility (Sema *s, uint32_t method, uint32_t use)
{
	ASTNode *decl = s->ast->nodes + method;

	if (!(decl->flags & NODE_FLAG_PRIV)) return;

	Symbol *fn = s->table.symbols + decl->sym;

	if (s->curr_class == fn->owner) return;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use),
			"operator '%s' of class '%s' is private", op_spelling(decl->op),
			types[fn->owner].name);
}

static uint32_t op_operand_param (Sema *s, uint32_t method)
{
	uint32_t args = s->ast->nodes[method].child;
	uint32_t first = s->ast->nodes[args].child;

	return first == NO_NODE ? NO_NODE : s->ast->nodes[first].next_bro;
}

static uint32_t adapt_checked_arg (Sema *s, uint32_t arg, TypeId arg_type, uint32_t param)
{
	TypeId want = s->ast->nodes[param].data_type;

	if (want == TYPE_ERROR || arg_type == TYPE_ERROR || arg_type == want) return arg;
	if (s->ast->nodes[param].flags & NODE_FLAG_REF_LOWERED) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + arg),
				"the left operand of a reversed operator cannot be passed"
				" by reference");
		return arg;
	}
	if (sema_array_slice_compat(arg_type, want)) return arg;

	int ok;
	uint32_t cast = force_cast(s, arg, arg_type, want, &ok);

	if (!ok)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + cast),
				"argument type %s does not match parameter type %s;"
				" use an explicit cast with 'as'",
				type_display_name(arg_type), types[want].name);
	if (type_kind(arg_type) == TK_ARRAY || type_kind(arg_type) == TK_SLICE)
		agg_untrack_root(s, cast);
	return cast;
}

static TypeId reverse_op_call (Sema *s, uint32_t idx, uint32_t method)
{
	uint32_t sym = s->ast->nodes[method].sym;
	TypeId cls = (TypeId)s->table.symbols[sym].owner;
	uint32_t operand = op_operand_param(s, method);
	uint32_t left = s->ast->nodes[idx].child;
	uint32_t right = s->ast->nodes[left].next_bro;

	if (receiver_is_const(s->ast->nodes[right].data_type)) {
		reject_const_receiver(s, right, s->ast->nodes[right].data_type, "operator");
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	uint32_t arg = left;
	if (operand != NO_NODE)
		arg = adapt_checked_arg(s, arg, s->ast->nodes[left].data_type, operand);
	s->ast->nodes[arg].next_bro = NO_NODE;
	uint32_t recv = adapt_receiver(s, right, s->ast->nodes[right].data_type, cls);

	if (recv == NO_NODE) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	const char *spelling = op_spelling(s->ast->nodes[method].op);
	Symbol *fn = s->table.symbols + sym;

	s->ast->nodes[idx].type = NODE_FN_CALL;
	s->ast->nodes[idx].flags &= ~NODE_FLAG_INDIRECT;
	s->ast->nodes[idx].sym = sym;
	s->ast->nodes[idx].str = (char *)spelling;
	s->ast->nodes[idx].len = (uint16_t)strlen(spelling);
	s->ast->nodes[idx].op = 0;
	s->ast->nodes[recv].next_bro = arg;
	s->ast->nodes[idx].child = recv;
	if (sym != s->curr_fn) fn->read = 1;
	s->ast->nodes[idx].data_type = type_unconst_of(fn->type);
	return s->ast->nodes[idx].data_type;
}

static inline int commutative_op (uint8_t op)
{
	return op == OP_ADD || op == OP_MUL || op == OP_AND || op == OP_OR
			|| op == OP_XOR || op == OP_EQ || op == OP_NE;
}

TypeId sema_class_reverse (Sema *s, uint32_t idx, uint8_t op, int *handled)
{
	uint32_t left = s->ast->nodes[idx].child;
	uint32_t right = s->ast->nodes[left].next_bro;
	TypeId cls = class_of(s->ast->nodes[right].data_type);

	*handled = 0;
	if (cls == TYPE_ERROR || !commutative_op(op)) return TYPE_ERROR;
	uint32_t method = class_op_node(s, cls, op);

	if (method == NO_NODE) return TYPE_ERROR;
	*handled = 1;
	uint32_t arg = left;
	int picked = sema_resolve_op(s, cls, op, &arg, 1, 1, &method);

	if (picked >= 2) {
		sema_report_op_overload(s, idx, op, picked);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	check_op_visibility(s, method, idx);
	TypeId type = reverse_op_call(s, idx, method);

	if (picked == 1) sema_pre_args_clear(s);
	return type;
}

static uint32_t make_not_node (Sema *s, uint32_t child, uint16_t line, uint16_t col);
static uint32_t truth_call (Sema *s, uint32_t value, uint32_t zero,
		uint32_t method, uint16_t line, uint16_t col);
static TypeId move_truth_into (Sema *s, uint32_t idx, uint32_t result, uint32_t next);

static TypeId derive_comparison (Sema *s, uint32_t idx, uint32_t receiver, uint32_t args, uint32_t method)
{
	uint16_t line = s->ast->nodes[idx].line;
	uint16_t col = s->ast->nodes[idx].col;
	uint32_t next = s->ast->nodes[idx].next_bro;
	uint32_t call = truth_call(s, receiver, args, method, line, col);
	uint32_t result = make_not_node(s, call, line, col);

	return move_truth_into(s, idx, result, next);
}

static TypeId fieldwise_comparison (Sema *s, uint32_t idx, uint32_t receiver, uint32_t args, uint8_t op)
{
	ASTNode *n = s->ast->nodes + idx;

	n->type = NODE_CLASS_EQ;
	n->u64 = op == OP_NE;
	n->data_type = TYPE_i64;
	n->type_node = NO_TYPE_NODE;
	s->ast->nodes[receiver].next_bro = args;
	return TYPE_i64;
}

static int resolve_op_method (Sema *s, uint32_t idx, TypeId cls, uint8_t op,
		uint32_t args, uint32_t *method)
{
	uint32_t chosen = *method;
	int picked = sema_resolve_op(s, cls, op, &args, 1, 0, &chosen);

	if (picked < 2) {
		*method = chosen;
		return picked;
	}
	sema_report_op_overload(s, idx, op, picked);
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return -1;
}

static int class_compare_fallback (Sema *s, uint32_t idx, uint32_t receiver,
		uint32_t args, TypeId cls, uint8_t op, int *checked)
{
	uint8_t other = op == OP_EQ ? OP_NE : OP_EQ;
	uint32_t alt = class_op_node(s, cls, other);
	int picked = 0;

	if (alt != NO_NODE && args != NO_NODE) {
		picked = resolve_op_method(s, idx, cls, other, args, &alt);
		if (picked < 0) return 1;
	}
	if (alt != NO_NODE) {
		check_op_visibility(s, alt, idx);
		derive_comparison(s, idx, receiver, args, alt);
		if (picked == 1) sema_pre_args_clear(s);
		return 1;
	}
	TypeId rhs = args == NO_NODE ? TYPE_ERROR : check_expr(s, args);

	*checked = 1;
	if (class_of(rhs) != cls) return 0;
	fieldwise_comparison(s, idx, receiver, args, op);
	return 1;
}

TypeId sema_class_operator (Sema *s, uint32_t idx, uint32_t args, uint8_t op, int *handled)
{
	uint32_t receiver = s->ast->nodes[idx].child;
	TypeId cls = class_of(s->ast->nodes[receiver].data_type);
	int checked = 0;
	int picked = 0;
	uint32_t method;

	*handled = 0;
	if (op == OP_NONE || cls == TYPE_ERROR) return TYPE_ERROR;
	*handled = 1;
	method = class_op_node(s, cls, op);
	if (method != NO_NODE && args != NO_NODE) {
		picked = resolve_op_method(s, idx, cls, op, args, &method);
		if (picked < 0) return TYPE_ERROR;
	}
	if (method == NO_NODE && (op == OP_EQ || op == OP_NE)
			&& class_compare_fallback(s, idx, receiver, args, cls, op, &checked))
		return s->ast->nodes[idx].data_type;
	if (method == NO_NODE) {
		const char *qual = unary_canon(op) ? "unary " : "";

		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"class '%s' has no %soperator '%s'", types[cls].name, qual,
				op_spelling(op));
		if (args != NO_NODE && !checked) check_expr(s, args);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	check_op_visibility(s, method, idx);
	TypeId type = sema_op_call(s, idx, receiver, args, method);

	if (picked == 1) sema_pre_args_clear(s);
	return type;
}

static uint32_t make_not_node (Sema *s, uint32_t child, uint16_t line, uint16_t col)
{
	ASTNode raw = {0};

	raw.type = NODE_NOT_L;
	raw.child = child;
	raw.next_bro = NO_NODE;
	raw.data_type = TYPE_i64;
	raw.line = line;
	raw.col = col;
	return sema_new_node(s, &raw);
}

static uint32_t truth_zero_literal (Sema *s, uint16_t line, uint16_t col)
{
	ASTNode raw = {0};

	raw.type = NODE_LIT_i64;
	raw.next_bro = NO_NODE;
	raw.line = line;
	raw.col = col;
	return sema_new_node(s, &raw);
}

static uint32_t class_op_zero (Sema *s, TypeId cls, uint8_t op)
{
	uint32_t best = NO_NODE;

	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) break;
		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;
			uint32_t operand;

			if (fn->type != NODE_FN_DEC || fn->op != op) continue;
			if (fn->sym == NO_SYMBOL) continue;
			operand = op_operand_param(s, m);
			if (operand == NO_NODE) continue;
			TypeId type = s->ast->nodes[operand].data_type;

			if (!is_integer_operand(type)) continue;
			if (type_canon(type_unconst_of(type)) == TYPE_i64) return m;
			if (best == NO_NODE) best = m;
		}
		cls = class_parent_of(cls);
	}
	return best;
}

static TypeId move_truth_into (Sema *s, uint32_t idx, uint32_t result, uint32_t next)
{
	ASTNode moved = s->ast->nodes[result];

	moved.next_bro = next;
	s->ast->nodes[idx] = moved;
	return s->ast->nodes[idx].data_type;
}



static uint32_t truth_call(Sema *s, uint32_t value, uint32_t zero, uint32_t method, uint16_t line, uint16_t col)
{
	ASTNode raw = {0};

	raw.type = NODE_ERROR;
	raw.next_bro = NO_NODE;
	raw.line = line;
	raw.col = col;
	uint32_t call = sema_new_node(s, &raw);

	sema_op_call(s, call, value, zero, method);
	return call;
}

TypeId sema_truth_value (Sema *s, uint32_t idx, TypeId type)
{
	TypeId cls = class_of(type);
	uint32_t zero = NO_NODE;
	int negate = 1;

	if (cls == TYPE_ERROR) return type;
	uint32_t ne = class_op_zero(s, cls, OP_NE);
	uint32_t eq = class_op_zero(s, cls, OP_EQ);
	int compares = 1;
	uint32_t method;

	if (ne != NO_NODE) {
		method = ne;
		negate = 0;
	} else if (eq != NO_NODE) {
		method = eq;
	} else {
		method = class_op_node(s, cls, OP_NOT);
		compares = 0;
		if (method == NO_NODE) {
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
					"class '%s' cannot be used as a truth value; define an"
					" operator '!=', '==' or '!'", types[cls].name);
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
	}
	uint16_t line = s->ast->nodes[idx].line;
	uint16_t col = s->ast->nodes[idx].col;
	uint32_t next = s->ast->nodes[idx].next_bro;
	ASTNode raw = s->ast->nodes[idx];
	raw.next_bro = NO_NODE;
	uint32_t value = sema_new_node(s, &raw);
	if (compares) zero = truth_zero_literal(s, line, col);
	check_op_visibility(s, method, idx);
	uint32_t result = truth_call(s, value, zero, method, line, col);
	if (negate) result = make_not_node(s, result, line, col);
	return move_truth_into(s, idx, result, next);
}

void maybe_copy_init (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	TypeId cls = n->child == NO_NODE ? TYPE_ERROR : class_of(n->data_type);

	if (cls == TYPE_ERROR || (n->flags & NODE_FLAG_STATIC)
			|| s->ast->nodes[n->child].type == NODE_CTOR_CALL)
		return;
	if (type_canon(type_unconst_of(s->ast->nodes[n->child].data_type)) != cls) return;
	uint32_t method = class_op_node(s, cls, OP_ASSIGN);

	if (method == NO_NODE) return;
	uint32_t init = n->child;
	ASTNode *in = s->ast->nodes + init;
	ASTNode ctor = {0};

	check_op_visibility(s, method, init);
	ctor.type = NODE_CTOR_CALL;
	ctor.sym = s->ast->nodes[method].sym;
	ctor.child = init;
	ctor.next_bro = NO_NODE;
	ctor.data_type = cls;
	ctor.line = in->line;
	ctor.col = in->col;
	uint32_t call = sema_new_node(s, &ctor);

	s->ast->nodes[idx].child = call;
}

typedef struct MethodCall {
	uint32_t dot;
	uint32_t base;
	uint32_t args;
	uint32_t method;
	char *name;
	uint16_t len;
	TypeId cls;
	TypeId base_type;
	int is_super;
} MethodCall;

static int find_method_call (Sema *s, uint32_t idx, MethodCall *mc)
{
	ASTNode *call = s->ast->nodes + idx;

	mc->dot = (uint32_t)call->u64;
	if (mc->dot == NO_NODE || s->ast->nodes[mc->dot].type != NODE_DOT) return 0;
	mc->base = s->ast->nodes[mc->dot].child;
	mc->name = s->ast->nodes[mc->dot].str;
	mc->len = s->ast->nodes[mc->dot].len;
	mc->args = call->child;
	mc->is_super = s->ast->nodes[mc->base].type == NODE_ID
			&& s->ast->nodes[mc->base].len == 5
			&& memcmp(s->ast->nodes[mc->base].str, "super", 5) == 0;

	TypeId base_type = check_expr(s, mc->base);

	if (base_type == TYPE_ERROR) return -1;
	mc->base_type = base_type;
	mc->cls = receiver_class(base_type);
	if (mc->cls == TYPE_ERROR) return 0;

	mc->method = class_method_node_at(s, mc->cls, mc->name, mc->len, NO_NODE);
	if (mc->method != NO_NODE) return 1;
	if (find_field(mc->cls, mc->name, mc->len)) return 0;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + mc->dot),
			"class '%s' has no method '%.*s'", types[mc->cls].name,
			(int)mc->len, mc->name);
	return -1;
}

static TypeId dispatch_method (Sema *s, uint32_t idx, MethodCall *mc)
{
	uint32_t sym = s->ast->nodes[mc->method].sym;
	TypeId owner = (TypeId)s->table.symbols[sym].owner;
	uint32_t receiver = NO_NODE;

	if (reject_special_call(s, mc->dot, sym)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	check_method_visibility(s, sym, mc->dot);
	if (class_fn_has_self(s, mc->method)) {
		reject_const_receiver(s, mc->base, mc->base_type, "method");
		receiver = adapt_receiver(s, mc->base, mc->base_type, owner);
		if (receiver == NO_NODE) {
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
		TypeId ptr = type_ptr_to(owner);

		sema_pre_arg_add(s, receiver, ptr);
	} else if (expr_has_effect(s, mc->base)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + mc->base),
				"the receiver of an associated function cannot have side effects");
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}

	s->ast->nodes[idx].str = mc->name;
	s->ast->nodes[idx].len = mc->len;
	TypeId result = finish_method_call(s, idx, sym, receiver, mc->args);

	if (!mc->is_super && s->ast->nodes[mc->method].vslot)
		s->ast->nodes[idx].vslot = s->ast->nodes[mc->method].vslot;
	return result;
}

static uint32_t ctor_args_node (Sema *s, uint32_t init)
{
	uint32_t params = s->ast->nodes[init].child;
	uint32_t first = s->ast->nodes[params].child;
	uint32_t rest = first;

	if (first != NO_NODE && (s->ast->nodes[first].flags & NODE_FLAG_SELF))
		rest = s->ast->nodes[first].next_bro;
	ASTNode args = s->ast->nodes[params];
	args.child = rest;
	return sema_new_node(s, &args);
}

static uint32_t ctor_fn_node (Sema *s, uint32_t init, uint32_t args_node)
{
	ASTNode fn = s->ast->nodes[init];

	fn.child = args_node;
	return sema_new_node(s, &fn);
}

void check_ctor_args (Sema *s, uint32_t call, uint32_t init)
{
	uint32_t args = ctor_args_node(s, init);
	uint32_t fn = ctor_fn_node(s, init, args);

	check_call_args(s, call, fn);
}

TypeId check_ctor_call (Sema *s, uint32_t idx, TypeId cls)
{
	uint32_t init = class_init_node(s, cls);
	uint32_t argc = 0;
	int picked = 0;

	for (uint32_t a = s->ast->nodes[idx].child; a != NO_NODE;
			a = s->ast->nodes[a].next_bro)
		argc++;

	if (init != NO_NODE) {
		uint32_t chosen = init;

		picked = sema_resolve_init(s, idx, cls, &chosen);
		if (picked >= 2) {
			sema_report_init_overload(s, idx, cls, picked);
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
		init = chosen;
		check_ctor_args(s, idx, init);
		if (picked == 1) sema_pre_args_clear(s);
	} else if (argc) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"class '%s' has no initializer; '%.*s(...)' cannot take arguments",
				types[cls].name, (int)s->ast->nodes[idx].len,
				s->ast->nodes[idx].str);
		for (uint32_t a = s->ast->nodes[idx].child; a != NO_NODE; ) {
			uint32_t next = s->ast->nodes[a].next_bro;

			check_expr(s, a);
			a = next;
		}
	}

	ASTNode *n = s->ast->nodes + idx;

	n->type = NODE_CTOR_CALL;
	n->sym = init == NO_NODE ? NO_SYMBOL : s->ast->nodes[init].sym;
	n->data_type = cls;
	return cls;
}

TypeId check_method_call (Sema *s, uint32_t idx, int *handled)
{
	MethodCall mc;
	uint32_t chosen = NO_NODE;
	int found = find_method_call(s, idx, &mc);

	*handled = found != 0;
	if (found < 0) s->ast->nodes[idx].data_type = TYPE_ERROR;
	if (found <= 0) return TYPE_ERROR;
	MethodRef ref = { mc.cls, mc.name, mc.len, 1 };
	int resolved = sema_resolve_method(s, idx, &ref, &chosen);
	if (resolved == 2) return s->ast->nodes[idx].data_type;
	if (resolved == 1) {
		mc.method = chosen;
		TypeId type = dispatch_method(s, idx, &mc);

		sema_pre_args_clear(s);
		return type;
	}
	return dispatch_method(s, idx, &mc);
}
