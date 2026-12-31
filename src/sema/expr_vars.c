#include "sema/common.h"
#include "sema/expr_internal.h"
#include "sema/tmpl.h"

#include <string.h>

TypeId check_literal (Sema *s, uint32_t idx)
{
	ASTNode *n = &s->ast->nodes[idx];
	switch (n->type)
	{
	case NODE_LIT_i64:
		n->data_type = n->u64 > INT64_MAX ? TYPE_UNTYPED_UINT : TYPE_UNTYPED_INT;
		break;
	case NODE_LIT_u64: n->data_type = TYPE_UNTYPED_UINT; break;
	case NODE_LIT_FLOAT: n->data_type = TYPE_f64; break;
	case NODE_LIT_CHAR: n->data_type = TYPE_UNTYPED_CHAR; break;
	case NODE_LIT_STR: n->data_type = TYPE_STR; break;
	default:
		n->data_type = TYPE_ERROR;
		break;
	}
	return n->data_type;
}

static TypeId check_init_ref (Sema *s, uint32_t idx, uint32_t sym_idx)
{
	Symbol *sym = &s->table.symbols[sym_idx];

	if (sym->decl == s->init_node) {
		ASTNode *n = s->ast->nodes + idx;

		error_report(s->err, ERR_ERROR, node_loc(n),
				"'%.*s' cannot be used in its own initializer", (int)n->len, n->str);
		n->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}

	if (sym->depth != 0) return sym->type;

	if (sym->state == INIT_PENDING) {
		uint32_t decl = sym->decl;

		check_global_var_init(s, decl);
		sym = s->table.symbols + sym_idx;
	}

	if (sym->state != INIT_CHECKING) return sym->type;
	ASTNode *n = s->ast->nodes + idx;

	error_report(s->err, ERR_ERROR, node_loc(n),
			"'%.*s' cannot be used in a circular initialization", (int)n->len, n->str);
	n->data_type = TYPE_ERROR;
	return TYPE_ERROR;
}

static int reject_special_value (Sema *s, uint32_t idx, Symbol *fn)
{
	uint16_t flags = fn->decl == NO_NODE ? 0 : s->ast->nodes[fn->decl].flags;

	if (!(flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY))) return 0;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"the %s of class '%s' cannot be used as a value",
			flags & NODE_FLAG_INIT ? "initializer" : "destructor",
			type_display_name(fn->owner));
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return 1;
}

static TypeId check_fn_value (Sema *s, uint32_t idx, uint32_t sym)
{
	ASTNode *n = s->ast->nodes + idx;
	Symbol *fn = s->table.symbols + sym;

	check_method_visibility(s, sym, idx);
	if (reject_special_value(s, idx, fn)) return TYPE_ERROR;
	if (fn->fn_type == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'%.*s' cannot be used as a value; it has optional or variadic parameters",
				(int)n->len, n->str);
		n->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	n->sym = sym;
	n->data_type = fn->fn_type;
	return n->data_type;
}

static int check_var_fn_value (Sema *s, uint32_t idx, uint32_t sym_idx, TypeId want, TypeId *out)
{
	ASTNode *n = s->ast->nodes + idx;
	Symbol *sy = &s->table.symbols[sym_idx];

	*out = TYPE_ERROR;
	if (n->tmpl != NO_TMPL) {
		*out = sema_resolve_tmpl_value(s, idx, want) ? s->ast->nodes[idx].data_type : TYPE_ERROR;
		return 1;
	}
	if (sy->kind == SYMBOL_FN && sema_fn_name_overloaded(s, idx)) {
		*out = sema_fn_value_expected(s, idx, want) ? s->ast->nodes[idx].data_type : TYPE_ERROR;
		return 1;
	}
	if (sy->kind == SYMBOL_FN && sy->is_template) {
		error_report(s->err, ERR_ERROR, node_loc(n), "template '%.*s' requires explicit type arguments", (int)n->len, n->str);
		n->data_type = TYPE_ERROR;
		return 1;
	}
	if (sy->kind == SYMBOL_FN) {
		*out = check_fn_value(s, idx, sym_idx);
		return 1;
	}
	return 0;
}

static int check_var_nonvar (Sema *s, uint32_t idx, uint32_t sym_idx)
{
	ASTNode *n = s->ast->nodes + idx;
	Symbol *sy = &s->table.symbols[sym_idx];

	if (sy->kind == SYMBOL_ENUM) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'%.*s' is an enum type, not a value", (int)n->len, n->str);
		n->data_type = TYPE_ERROR;
		return 1;
	}
	if (sy->kind == SYMBOL_TYPE) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'%.*s' is a type, not a variable", (int)n->len, n->str);
		n->data_type = TYPE_ERROR;
		return 1;
	}
	return 0;
}

TypeId check_var_ref (Sema *s, uint32_t idx, int init_refs, TypeId want)
{
	ASTNode *n = s->ast->nodes + idx;

	if (n->type == NODE_ID && n->len == 5 && memcmp(n->str, "super", 5) == 0 && s->curr_class != TYPE_ERROR) return check_super_expr(s, idx);
	uint32_t sym_idx = sema_lookup(s, n->str, n->len);

	if (sym_idx == NO_SYMBOL) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'%.*s' is not declared", (int)n->len, n->str);
		n->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	TypeId out;
	if (check_var_fn_value(s, idx, sym_idx, want, &out)) return out;
	if (check_var_nonvar(s, idx, sym_idx)) return TYPE_ERROR;
	n->sym = sym_idx;
	if (init_refs && s->init_node != NO_NODE && s->table.symbols[sym_idx].kind == SYMBOL_VAR) {
		if (check_init_ref(s, idx, sym_idx) == TYPE_ERROR) return TYPE_ERROR;
	}
	n->data_type = s->table.symbols[sym_idx].type;
	return n->data_type;
}

static void warn_unassigned (Sema *s, uint32_t idx, TypeId type)
{
	ASTNode *n = s->ast->nodes + idx;

	if (type == TYPE_ERROR || n->sym == NO_SYMBOL) return;
	if (s->table.symbols[n->sym].kind == SYMBOL_FN) return;
	if (s->table.symbols[n->sym].assigned) return;

	error_report(s->err, ERR_WARNING, node_loc(n),
			"'%.*s' is used without being assigned", (int)n->len, n->str);
}

void mark_read (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	int direct = n->type == NODE_ID;

	while (n->type == NODE_DEREF || n->type == NODE_INDEX || n->type == NODE_DOT)
		n = s->ast->nodes + n->child;
	if (n->type != NODE_ID || n->sym == NO_SYMBOL) return;

	Symbol *sym = s->table.symbols + n->sym;
	sym->read = 1;
	sym->pending_write = 0;
	if (direct && sym->agg_slots) agg_whole_read(s, n->sym);
}

static void record_dead_write (Sema *s, uint32_t sym, uint32_t node)
{
	if (s->dead_count >= s->dead_cap) {
		uint32_t old_cap = s->dead_cap;

		s->dead_cap <<= 1;
		s->dead = arena_realloc(s->arena, s->dead,
				sizeof(DeadWrite) * old_cap, sizeof(DeadWrite) * s->dead_cap);
	}

	s->dead[s->dead_count].sym = sym;
	s->dead[s->dead_count].node = node;
	s->dead_count++;
}

void sym_write (Sema *s, uint32_t sym, uint32_t node)
{
	if (sym == NO_SYMBOL) return;

	Symbol *sp = &s->table.symbols[sym];
	if (sp->kind != SYMBOL_VAR && sp->kind != SYMBOL_PARAM) return;
	if (sp->depth == 0 || sp->addressed || sp->is_static) return;

	if (sp->pending_write)
		record_dead_write(s, sym, sp->write_node);

	sp->pending_write = 1;
	sp->write_node = node;
}

static void set_null_state (Sema *s, uint32_t left, uint8_t left_kind, int is_null)
{
	if (left_kind != NODE_ID) return;
	uint32_t sym = s->ast->nodes[left].sym;
	if (sym != NO_SYMBOL) s->table.symbols[sym].null_known = is_null != 0;
}

static int id_by_ref (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	return n->sym != NO_SYMBOL && s->table.symbols[n->sym].by_ref;
}

TypeId check_id (Sema *s, uint32_t idx, TypeId want)
{
	TypeId type = check_var_ref(s, idx, 1, want);

	if (type != TYPE_ERROR && id_by_ref(s, idx))
		type = sema_ref_value(s, idx);
	warn_unassigned(s, idx, type);
	mark_read(s, idx);
	return type;
}

void warn_null_deref (Sema *s, uint32_t idx, uint32_t child)
{
	ASTNode *n = s->ast->nodes + child;

	if (n->type != NODE_ID || n->sym == NO_SYMBOL) return;
	if (!s->table.symbols[n->sym].null_known) return;

	error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + idx),
			"null pointer dereference: '%.*s' is NULL here",
			(int)n->len, n->str);
}

static uint32_t lvalue_root (Sema *s, uint32_t idx);

static void check_const_write (Sema *s, uint32_t idx, TypeId type)
{
	if (!type_is_const(type)) return;

	uint32_t root = lvalue_root(s, idx);

	if (root != NO_NODE) {
		ASTNode *id = s->ast->nodes + root;

		if (id->sym != NO_SYMBOL && type_is_const(s->table.symbols[id->sym].type)) {
			Symbol *sym = &s->table.symbols[id->sym];

			error_report(s->err, ERR_ERROR, node_loc(id),
					"cannot modify const %s '%.*s'",
					sym->kind == SYMBOL_PARAM ? "parameter" : "variable",
					(int)sym->len, sym->name);
			return;
		}
	}
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"cannot modify a const value of type %s", type_display_name(type));
}

static TypeId check_lvalue (Sema *s, uint32_t idx)
{
	switch (s->ast->nodes[idx].type)
	{
	case NODE_ID: {
		TypeId type = check_var_ref(s, idx, 1, TYPE_ERROR);
		ASTNode *n = s->ast->nodes + idx;

		if (type != TYPE_ERROR && n->sym != NO_SYMBOL
				&& s->table.symbols[n->sym].kind == SYMBOL_FN) {
			error_report(s->err, ERR_ERROR, node_loc(n),
					"'%.*s' is a function, not a variable", (int)n->len, n->str);
			n->data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
		if (type != TYPE_ERROR && id_by_ref(s, idx))
			return sema_ref_value(s, idx);
		return type;
	}
	case NODE_DEREF: return check_deref(s, idx);
	case NODE_INDEX: {
		TypeId type = check_index(s, idx);
		ASTNode *n = s->ast->nodes + idx;

		if (n->type == NODE_FN_CALL && n->op == OP_INDEX) {
			error_report(s->err, ERR_ERROR, node_loc(n),
					"cannot modify a value returned by operator '[]'"
					" when it returns a pointer");
			n->data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
		return type;
	}
	case NODE_DOT: return check_dot(s, idx);
	default: return TYPE_ERROR;
	}
}

static uint32_t lvalue_root (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	while (n->type == NODE_DOT || n->type == NODE_INDEX)
		n = s->ast->nodes + n->child;
	if (n->type != NODE_ID) return NO_NODE;
	return (uint32_t)(n - s->ast->nodes);
}

static TypeId reject_place (Sema *s, uint32_t idx, uint32_t right, const char *what)
{
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"%s must be a variable", what);
	if (right != NO_NODE) check_expr(s, right);
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return TYPE_ERROR;
}

static void mark_assigned (Sema *s, uint32_t left)
{
	ASTNode *n = &s->ast->nodes[left];

	while (n->type == NODE_DEREF || n->type == NODE_INDEX || n->type == NODE_DOT)
		n = &s->ast->nodes[n->child];
	if (n->type == NODE_ID && n->sym != NO_SYMBOL)
		s->table.symbols[n->sym].assigned = 1;
}

static int bitfield_fits (const StructField *f, uint64_t bits)
{
	if (f->bits >= 64) return 1;
	if (!types[f->type].sign) return bits <= (((uint64_t)1 << f->bits) - 1);

	int64_t v = (int64_t)bits;
	int64_t limit = (int64_t)((uint64_t)1 << (f->bits - 1));

	return v >= -limit && v <= limit - 1;
}

static const StructField *bitfield_field (Sema *s, uint32_t lhs)
{
	ASTNode *n = s->ast->nodes + lhs;

	if (n->type != NODE_DOT || !(n->flags & NODE_FLAG_BITFIELD)) return NULL;
	return find_field(s->ast->nodes[n->child].data_type, n->str, n->len);
}

void warn_bitfield_truncation (Sema *s, const StructField *f, uint32_t value)
{
	if (!f || !f->bits) return;
	if (f->bits == types[f->type].size * 8u) return;
	if (s->ast->nodes[value].data_type == TYPE_ERROR) return;

	uint64_t bits;
	if (!lit_node_bits(s, s->ast->nodes + value, &bits)) return;
	if (bitfield_fits(f, bits)) return;

	if (types[f->type].sign)
		error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + value),
				"value %lld does not fit in a %u-bit bitfield; it will be truncated",
				(long long)(int64_t)bits, f->bits);
	else error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + value),
			"value %llu does not fit in a %u-bit bitfield; it will be truncated",
			(unsigned long long)bits, f->bits);
}

static void warn_self_assign (Sema *s, uint32_t left, uint32_t right)
{
	ASTNode *l = s->ast->nodes + left;
	ASTNode *r = s->ast->nodes + right;

	if (l->type != NODE_ID || r->type != NODE_ID) return;
	if (l->sym == NO_SYMBOL || l->sym != r->sym) return;

	error_report(s->err, ERR_WARNING, node_loc(l),
			"'%.*s' is assigned to itself; this has no effect",
			(int)l->len, l->str);
}

static TypeId assign_type_error (Sema *s, uint32_t idx, TypeId l, TypeId r)
{
	const char *hint = r == TYPE_VOID
			? "a void value cannot be used here"
			: "use an explicit cast with 'as'";

	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"cannot assign %s to a variable of type %s; %s",
			type_display_name(r), type_display_name(l), hint);
	return TYPE_ERROR;
}

static int lvalue_view (Sema *s, uint32_t left)
{
	return s->ast->nodes[left].type == NODE_ID
			&& s->ast->nodes[left].sym != NO_SYMBOL
			&& s->table.symbols[s->ast->nodes[left].sym].view;
}

static void view_assign_error (Sema *s, uint32_t idx, TypeId view, TypeId rhs)
{
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"cannot assign %s to a view of type %s; a view requires an array"
			" or slice of the same rank and element type, with the same size"
			" in every sized dimension",
			type_display_name(rhs), type_display_name(view));
}

static int assign_lhs_bad (Sema *s, uint32_t idx, uint32_t left, uint32_t right, uint8_t left_kind)
{
	if (left_kind != NODE_ID && left_kind != NODE_DEREF &&
			left_kind != NODE_INDEX && left_kind != NODE_DOT) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"left side of '=' must be a variable");
		check_expr(s, right);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}

	if (left_kind == NODE_DOT) {
		ASTNode *dot_left = s->ast->nodes + s->ast->nodes[left].child;
		if (dot_left->type == NODE_ID) {
			uint32_t sym_idx = sema_lookup(s, dot_left->str, dot_left->len);
			if (sym_idx != NO_SYMBOL) {
				TypeId ct = s->table.symbols[sym_idx].type;
				if (type_kind(ct) == TK_ARRAY || type_kind(ct) == TK_SLICE) {
					error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
							"left side of '=' must be a variable");
					check_expr(s, right);
					s->ast->nodes[idx].data_type = TYPE_ERROR;
					return 1;
				}
			}
		}
	}
	return 0;
}

static int assign_agg_bad (Sema *s, uint32_t idx, int view, int slice_field, TypeId l)
{
	if (view || slice_field
			|| (type_kind(l) != TK_ARRAY && type_kind(l) != TK_SLICE)) return 0;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"cannot assign a value of type %s; arrays and slices"
			" must be modified element by element", type_display_name(l));
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return 1;
}

static int assign_inherited_op(Sema *s, uint32_t idx, uint32_t left, uint32_t right, TypeId cls, uint32_t method, uint8_t left_kind)
{
	TypeId r = check_expr_expect(s, right, cls);

	if (r == TYPE_ERROR) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	if (type_canon(type_unconst_of(r)) != cls) {
		assign_type_error(s, idx, cls, r);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	uint32_t msym = s->ast->nodes[method].sym;
	ASTNode *mn = s->ast->nodes + method;
	uint32_t ret = s->ast->nodes[mn->child].next_bro;

	mark_assigned(s, left);
	set_null_state(s, left, left_kind, 0);
	mark_read(s, left);
	if (left_kind == NODE_ID) sym_write(s, s->ast->nodes[left].sym, idx);
	agg_store(s, left, idx);
	mark_read(s, left);
	s->ast->nodes[idx].op = 1;
	s->ast->nodes[idx].sym = msym;
	s->ast->nodes[idx].data_type = s->ast->nodes[ret].data_type;
	return 1;
}

static int assign_copy_op(Sema *s, uint32_t idx, uint32_t left, uint32_t right, TypeId l, uint8_t left_kind)
{
	if (l == TYPE_ERROR || type_kind(type_canon(type_unconst_of(l))) != TK_CLASS)
		return 0;
	TypeId cls = type_canon(type_unconst_of(l));
	uint32_t method = class_op_node(s, cls, OP_ASSIGN);

	if (method == NO_NODE) return 0;
	if (is_tmpl_decl(s, method)) {
		uint32_t chosen = method;
		int picked = sema_resolve_op(s, cls, OP_ASSIGN, &right, 1, 0, &chosen, idx);
		if (picked == 4) return 1;
		if (picked >= 2) {
			sema_report_op_overload(s, idx, OP_ASSIGN, picked);
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return 1;
		}
		method = chosen;
	}
	check_op_visibility(s, method, idx);
	uint32_t msym = s->ast->nodes[method].sym;
	Symbol *ms = msym == NO_SYMBOL ? NULL : s->table.symbols + msym;

	if (ms && ms->owner != cls)
		return assign_inherited_op(s, idx, left, right, cls, method, left_kind);
	mark_assigned(s, left);
	set_null_state(s, left, left_kind, 0);
	mark_read(s, left);
	if (left_kind == NODE_ID) sym_write(s, s->ast->nodes[left].sym, idx);
	agg_store(s, left, idx);
	mark_read(s, left);
	sema_op_call(s, idx, left, right, method);
	return 1;
}

static int assign_view_ok (Sema *s, uint32_t idx, TypeId l, TypeId r)
{
	if (sema_array_slice_compat(r, l)) return 1;
	view_assign_error(s, idx, l, r);
	s->ast->nodes[idx].data_type = TYPE_ERROR;
	return 0;
}

static void assign_finish (Sema *s, uint32_t idx, uint32_t left,
		uint8_t left_kind, uint32_t right)
{
	if (left_kind == NODE_ID)
		sym_set_stack_slice(s, s->ast->nodes[left].sym, right);
	if (left_kind == NODE_DOT)
		warn_bitfield_truncation(s, bitfield_field(s, left), right);
	agg_store(s, left, idx);
}

TypeId check_assign (Sema *s, uint32_t idx)
{
	uint32_t left = s->ast->nodes[idx].child;
	uint32_t right = s->ast->nodes[left].next_bro;
	uint8_t left_kind = s->ast->nodes[left].type;

	if (assign_lhs_bad(s, idx, left, right, left_kind)) return TYPE_ERROR;
	uint32_t saved_root = s->write_root;

	s->write_root = lvalue_root(s, left);
	TypeId l = check_lvalue(s, left);
	s->write_root = saved_root;
	check_const_write(s, left, l);

	if (left_kind == NODE_DOT && s->ast->nodes[left].type != NODE_DOT)
		return reject_place(s, idx, right, "left side of '='");
	if (assign_copy_op(s, idx, left, right, l, left_kind)) return s->ast->nodes[idx].data_type;
	TypeId r = check_expr_expect(s, right, l);

	warn_self_assign(s, left, right);
	mark_assigned(s, left);
	set_null_state(s, left, left_kind, is_null_value(s, right));
	if (left_kind == NODE_ID) sym_write(s, s->ast->nodes[left].sym, idx);

	if (l == TYPE_ERROR || r == TYPE_ERROR) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	int view = lvalue_view(s, left);
	int slice_field = (left_kind == NODE_DOT || left_kind == NODE_ID) && type_dyn_rank(l) > 0;

	if (assign_agg_bad(s, idx, view, slice_field, l)) return TYPE_ERROR;
	if (view) {
		if (!assign_view_ok(s, idx, l, r)) return TYPE_ERROR;
	} else if (l != r) {
		int ok;
		right = force_cast(s, right, r, l, &ok);
		s->ast->nodes[left].next_bro = right;
		if (!ok) return assign_type_error(s, idx, l, r);
	}
	assign_finish(s, idx, left, left_kind, right);
	s->ast->nodes[idx].data_type = l;
	return l;
}

static TypeId adapt_compound_rhs(Sema *s, uint32_t idx, uint32_t left, uint32_t right, TypeId l, TypeId r)
{
	uint8_t op = compound_base[s->ast->nodes[idx].type];

	if (op == NODE_LS || op == NODE_RS) {
		finalize_type(s, right, r);
		return l;
	}

	if (l != r) {
		int ok;
		uint32_t cast = force_cast(s, right, r, l, &ok);
		s->ast->nodes[left].next_bro = cast;
		if (!ok) {
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
					"cannot assign %s to a variable of type %s;"
					" use an explicit cast with 'as'",
					type_display_name(r), type_display_name(l));
			return TYPE_ERROR;
		}
		if (s->ast->nodes[cast].data_type == TYPE_ERROR) return TYPE_ERROR;
		right = cast;
	}

	uint64_t bits;
	if ((op == NODE_DIV || op == NODE_MOD) && !type_is_float(l)
			&& lit_node_bits(s, s->ast->nodes + right, &bits) && bits == 0) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + right),
				"division by zero");
		return TYPE_ERROR;
	}
	return l;
}

static int reject_compound_dot_array_slice (Sema *s, uint32_t idx, uint32_t left,
		uint32_t right)
{
	ASTNode *dot_left = s->ast->nodes + s->ast->nodes[left].child;
	if (dot_left->type != NODE_ID) return 0;
	uint32_t sym_idx = sema_lookup(s, dot_left->str, dot_left->len);
	if (sym_idx == NO_SYMBOL) return 0;
	TypeId ct = s->table.symbols[sym_idx].type;
	if (type_kind(ct) != TK_ARRAY && type_kind(ct) != TK_SLICE) return 0;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"left side of compound assignment must be a variable");
	check_expr(s, right);
	return 1;
}

static int validate_compound_left (Sema *s, uint32_t idx, uint32_t left,
		uint8_t left_kind, uint32_t right)
{
	if (left_kind != NODE_ID && left_kind != NODE_DEREF
			&& left_kind != NODE_INDEX && left_kind != NODE_DOT) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"left side of compound assignment must be a variable");
		check_expr(s, right);
		return 0;
	}
	if (left_kind == NODE_DOT && reject_compound_dot_array_slice(s, idx, left, right))
		return 0;
	return 1;
}

static void mark_compound_target (Sema *s, uint32_t idx, uint32_t left, uint8_t left_kind, TypeId l)
{
	warn_unassigned(s, left, l);
	mark_read(s, left);
	mark_assigned(s, left);
	set_null_state(s, left, left_kind, 0);
	if (left_kind == NODE_ID) sym_write(s, s->ast->nodes[left].sym, idx);
	agg_store(s, left, idx);
}

static int check_compound_type_valid (Sema *s, uint32_t idx, TypeId l, TypeId r)
{
	if (l == TYPE_ERROR || r == TYPE_ERROR) return 0;
	if (type_is_aggregate(l)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operator cannot be applied to a value of type %s",
				type_display_name(l));
		return 0;
	}
	if (l == TYPE_VOID || r == TYPE_VOID) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operator cannot be applied to a value of type void");
		return 0;
	}
	return 1;
}

static TypeId check_compound_ptr(Sema *s, uint32_t idx, uint8_t op, TypeId l, TypeId r, uint32_t right)
{
	if (op != NODE_ADD && op != NODE_SUB) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operator cannot be applied to a value of type %s",
				type_display_name(l));
		return TYPE_ERROR;
	}
	TypeId repr = type_ptr_repr(l);
	if (type_kind(types[repr].base) == TK_FN) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"pointer arithmetic on a function pointer is not allowed");
		return TYPE_ERROR;
	}
	if (type_unconst_of(types[repr].base) == TYPE_VOID) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"pointer arithmetic on 'ptr void' is not allowed");
		return TYPE_ERROR;
	}
	if (!is_integer_operand(r)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"pointer compound assignment requires an integer offset");
		return TYPE_ERROR;
	}
	r = finalize_type(s, right, r);
	return l;
}

static TypeId check_compound_regular(Sema *s, uint32_t idx, uint32_t left, TypeId l, TypeId r, uint32_t right)
{
	r = adapt_compound_rhs(s, idx, left, right, l, r);
	return r == TYPE_ERROR ? TYPE_ERROR : l;
}

static uint8_t compound_op (uint8_t node_type, uint8_t *assign)
{
	switch (node_type)
	{
	case NODE_ADD_ASSIGN: *assign = OP_ADD_ASSIGN; return OP_ADD;
	case NODE_SUB_ASSIGN: *assign = OP_SUB_ASSIGN; return OP_SUB;
	case NODE_MUL_ASSIGN: *assign = OP_MUL_ASSIGN; return OP_MUL;
	case NODE_DIV_ASSIGN: *assign = OP_DIV_ASSIGN; return OP_DIV;
	case NODE_MOD_ASSIGN: *assign = OP_MOD_ASSIGN; return OP_MOD;
	case NODE_AND_A_ASSIGN: *assign = OP_AND_ASSIGN; return OP_AND;
	case NODE_OR_A_ASSIGN: *assign = OP_OR_ASSIGN; return OP_OR;
	case NODE_XOR_ASSIGN: *assign = OP_XOR_ASSIGN; return OP_XOR;
	case NODE_LS_ASSIGN: *assign = OP_SHL_ASSIGN; return OP_SHL;
	case NODE_RS_ASSIGN: *assign = OP_SHR_ASSIGN; return OP_SHR;
	default: *assign = OP_NONE; return OP_NONE;
	}
}

static uint32_t clone_subtree (Sema *s, uint32_t idx);

static uint32_t clone_siblings (Sema *s, uint32_t first)
{
	uint32_t head = NO_NODE;
	uint32_t tail = NO_NODE;

	while (first != NO_NODE) {
		uint32_t next = s->ast->nodes[first].next_bro;
		uint32_t copy = clone_subtree(s, first);

		if (head == NO_NODE) head = copy;
		else s->ast->nodes[tail].next_bro = copy;
		tail = copy;
		first = next;
	}
	return head;
}

static uint32_t clone_subtree (Sema *s, uint32_t idx)
{
	ASTNode raw = s->ast->nodes[idx];
	uint32_t child = s->ast->nodes[idx].child;
	uint32_t copy = sema_new_node(s, &raw);

	s->ast->nodes[copy].next_bro = NO_NODE;
	uint32_t cloned = clone_siblings(s, child);

	s->ast->nodes[copy].child = cloned;
	return copy;
}

static TypeId desugar_class_compound (Sema *s, uint32_t idx, uint32_t left, uint32_t right)
{
	uint8_t base_node = compound_base[s->ast->nodes[idx].type];
	uint16_t line = s->ast->nodes[idx].line;
	uint16_t col = s->ast->nodes[idx].col;
	uint32_t target = clone_subtree(s, left);
	uint32_t read = clone_subtree(s, left);
	ASTNode raw = {0};

	raw.type = base_node;
	raw.child = read;
	raw.next_bro = NO_NODE;
	raw.line = line;
	raw.col = col;
	uint32_t binop = sema_new_node(s, &raw);

	s->ast->nodes[read].next_bro = right;
	ASTNode *n = s->ast->nodes + idx;

	n->type = NODE_ASSIGN;
	n->flags = 0;
	n->op = 0;
	n->sym = NO_SYMBOL;
	n->u64 = 0;
	n->data_type = 0;
	n->child = target;
	s->ast->nodes[target].next_bro = binop;
	return check_assign(s, idx);
}

static int class_compound_assign(Sema *s, uint32_t idx, uint32_t left, uint32_t right, TypeId l, uint8_t left_kind)
{
	if (l == TYPE_ERROR || type_kind(type_canon(type_unconst_of(l))) != TK_CLASS)
		return 0;
	TypeId cls = type_canon(type_unconst_of(l));
	uint8_t assign;
	uint8_t base = compound_op(s->ast->nodes[idx].type, &assign);
	uint32_t method = class_op_node(s, cls, assign);

	if (method != NO_NODE) {
		uint32_t arg = right;
		int picked = sema_resolve_op(s, cls, assign, &arg, 1, 0, &method, idx);

		if (picked == 4) return 1;
		if (picked >= 2) {
			sema_report_op_overload(s, idx, assign, picked);
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return 1;
		}
		check_op_visibility(s, method, idx);
		mark_compound_target(s, idx, left, left_kind, l);
		sema_op_call(s, idx, left, right, method);
		if (picked == 1) sema_pre_args_clear(s);
		return 1;
	}
	method = class_op_node(s, cls, base);
	if (method == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no operator '%s' or '%s'", type_display_name(cls), op_spelling(assign), op_spelling(base));
		check_expr(s, right);
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return 1;
	}
	check_op_visibility(s, method, idx);
	desugar_class_compound(s, idx, left, right);
	return 1;
}

TypeId check_compound_assign (Sema *s, uint32_t idx)
{
	uint32_t left = s->ast->nodes[idx].child;
	uint8_t left_kind = s->ast->nodes[left].type;
	uint32_t right = s->ast->nodes[left].next_bro;
	uint8_t op = compound_base[s->ast->nodes[idx].type];

	if (!validate_compound_left(s, idx, left, left_kind, right)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}

	uint32_t saved_root = s->write_root;

	s->write_root = lvalue_root(s, left);
	TypeId l = check_lvalue(s, left);
	s->write_root = saved_root;
	check_const_write(s, left, l);
	if (left_kind == NODE_DOT && s->ast->nodes[left].type != NODE_DOT)
		return reject_place(s, idx, right, "left side of compound assignment");
	if (class_compound_assign(s, idx, left, right, l, left_kind))
		return s->ast->nodes[idx].data_type;
	mark_compound_target(s, idx, left, left_kind, l);
	TypeId r = check_expr(s, right);

	if (!check_compound_type_valid(s, idx, l, r)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	if (type_is_float(l) && !float_binary_ok(op)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operator cannot be applied to a value of type %s",
				type_display_name(l));
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}

	if (type_ptr_repr(l) != TYPE_ERROR) {
		TypeId result = check_compound_ptr(s, idx, op, l, r, right);
		s->ast->nodes[idx].data_type = result;
		return result;
	}

	TypeId result = check_compound_regular(s, idx, left, l, r, right);
	s->ast->nodes[idx].data_type = result;
	return result;
}

static uint32_t multi_rhs (Sema *s, uint32_t idx)
{
	uint32_t node = s->ast->nodes[idx].child;

	while (s->ast->nodes[node].next_bro != NO_NODE)
		node = s->ast->nodes[node].next_bro;
	return node;
}

static uint32_t call_ret_list (Sema *s, uint32_t call)
{
	ASTNode *n = s->ast->nodes + call;
	uint32_t decl;

	if (n->type != NODE_FN_CALL || (n->flags & NODE_FLAG_INDIRECT)) return NO_NODE;
	if (n->sym == NO_SYMBOL) return NO_NODE;

	decl = s->table.symbols[n->sym].decl;
	if (decl == NO_NODE) return NO_NODE;
	return s->ast->nodes[s->ast->nodes[decl].child].next_bro;
}

static void check_multi_decl (Sema *s, uint32_t target, TypeId want)
{
	ASTNode *n = s->ast->nodes + target;

	resolve_type_node(s, n);
	n = s->ast->nodes + target;
	check_storage_decl(s, n);

	TypeId t = n->data_type;

	if (t == TYPE_VOID) {
		t = want;
		n->data_type = t;
	}

	if (t != TYPE_ERROR && type_kind(t) == TK_ARRAY && !sema_array_slice_compat(want, t))
		error_report(s->err, ERR_ERROR, node_loc(n),
				"cannot assign a value of type %s; arrays and slices"
				" must be modified element by element", type_display_name(t));
	else if (want != TYPE_ERROR && t != TYPE_ERROR && t != want
			&& type_kind(t) != TK_ARRAY && !sema_implicit_cast_ok(want, t))
		error_report(s->err, ERR_ERROR, node_loc(n),
				"cannot assign %s to a variable of type %s;"
				" use an explicit cast with 'as'",
				type_display_name(want), type_display_name(t));

	uint32_t sym = sema_declare(s, target, SYMBOL_VAR, t);

	s->table.symbols[sym].assigned = 1;
	agg_init_all(s, sym);
}

static void check_multi_lvalue (Sema *s, uint32_t target, TypeId want, uint32_t rhs)
{
	uint8_t kind = s->ast->nodes[target].type;

	if (kind != NODE_ID && kind != NODE_DEREF && kind != NODE_INDEX
			&& kind != NODE_DOT) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + target),
				"left side of '=' must be a variable");
		s->ast->nodes[target].data_type = TYPE_ERROR;
		return;
	}

	uint32_t saved_root = s->write_root;

	s->write_root = lvalue_root(s, target);
	TypeId l = check_lvalue(s, target);
	s->write_root = saved_root;
	check_const_write(s, target, l);

	if (l == TYPE_ERROR) return;

	ASTNode *n = s->ast->nodes + target;
	int slice_field = (kind == NODE_DOT || kind == NODE_ID) && type_dyn_rank(l) > 0;
	int view = lvalue_view(s, target);

	if (view) {
		if (want != TYPE_ERROR) assign_view_ok(s, target, l, want);
	} else if ((type_kind(l) == TK_ARRAY || type_kind(l) == TK_SLICE) && !slice_field)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"cannot assign a value of type %s; arrays and slices"
				" must be modified element by element", type_display_name(l));
	else if (want != TYPE_ERROR && l != want && !sema_implicit_cast_ok(want, l))
		error_report(s->err, ERR_ERROR, node_loc(n),
				"cannot assign %s to a variable of type %s;"
				" use an explicit cast with 'as'",
				type_display_name(want), type_display_name(l));

	mark_assigned(s, target);
	set_null_state(s, target, kind, 0);
	if (kind == NODE_ID) {
		sym_write(s, n->sym, target);
		sym_set_stack_slice(s, n->sym, rhs);
	}
	agg_store(s, target, target);
}

static void check_multi_target (Sema *s, uint32_t target, TypeId want, uint32_t rhs)
{
	uint8_t kind = s->ast->nodes[target].type;

	if (kind == NODE_VAR_DEC || kind == NODE_ARR_DEC)
		check_multi_decl(s, target, want);
	else check_multi_lvalue(s, target, want, rhs);
}

void check_multi_assign (Sema *s, uint32_t idx)
{
	uint32_t rhs = multi_rhs(s, idx);
	uint32_t count = 0;
	uint32_t ret = NO_NODE;
	TypeId sig = TYPE_ERROR;

	check_expr(s, rhs);
	ret = call_ret_list(s, rhs);

	ASTNode *call = s->ast->nodes + rhs;
	if (call->type == NODE_FN_CALL && (call->flags & NODE_FLAG_INDIRECT)) {
		sig = types[call->sym].base;
		count = types[sig].ret_count;
	} else if (ret != NO_NODE) {
		count = ast_ret_count(s->ast, ret);
	}
	if (count < 2) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + rhs),
				"the right side of a multi-assignment must be a call to a"
				" function that returns several values");
		ret = NO_NODE;
		count = 0;
	}
	uint32_t target = s->ast->nodes[idx].child;
	uint32_t n = 0;
	while (target != rhs) {
		uint32_t next = s->ast->nodes[target].next_bro;
		TypeId want = TYPE_ERROR;

		if (n < count)
			want = sig != TYPE_ERROR ? types[sig].rets[n]
					: s->ast->nodes[ast_ret_at(s->ast, ret, n)].data_type;
		check_multi_target(s, target, want, rhs);
		target = next;
		n++;
	}
	if (count && n > count)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"this function returns %u values, but %u are assigned",
				count, n);
	s->ast->nodes[idx].data_type = TYPE_VOID;
}

static uint32_t local_base (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	while (n->child != NO_NODE && (n->type == NODE_CAST || n->type == NODE_ADDR
			|| n->type == NODE_INDEX
			|| (n->type == NODE_DOT && type_kind(n->data_type) == TK_ARRAY)))
		n = s->ast->nodes + n->child;
	if (n->type != NODE_ID || n->sym == NO_SYMBOL) return NO_SYMBOL;

	Symbol *sym = &s->table.symbols[n->sym];

	if (sym->kind != SYMBOL_VAR || sym->depth == 0 || sym->is_static)
		return NO_SYMBOL;
	return n->sym;
}

static int stack_storage (Symbol *sym)
{
	TypeId t = sym->type;

	if (sym->view) return sym->stack_slice;
	if (type_kind(t) == TK_ARRAY || type_is_struct_like(t)) return 1;
	return type_dyn_rank(t) > 0 && sym->stack_slice;
}

void sym_set_stack_slice (Sema *s, uint32_t sym, uint32_t rhs)
{
	if (sym == NO_SYMBOL || rhs == NO_NODE) return;
	Symbol *sp = &s->table.symbols[sym];
	if (type_dyn_rank(sp->type) == 0 && !sp->view) return;
	uint32_t root = local_base(s, rhs);
	sp->stack_slice = root != NO_SYMBOL && stack_storage(&s->table.symbols[root]);
}

void warn_stack_return (Sema *s, uint32_t val, TypeId ret)
{
	if (type_ptr_repr(ret) == TYPE_ERROR && type_kind(ret) != TK_ARRAY
			&& type_dyn_rank(ret) == 0)
		return;

	uint32_t root = local_base(s, val);

	if (root == NO_SYMBOL) return;
	ASTNode *v = s->ast->nodes + val;
	while (v->type == NODE_CAST && v->child != NO_NODE)
		v = s->ast->nodes + v->child;
	if (v->type != NODE_ADDR && !stack_storage(&s->table.symbols[root])) return;

	Symbol *sym = s->table.symbols + root;
	error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + val),
			type_dyn_rank(ret) > 0
			? "returning a slice of the local '%.*s'; it dangles when the function returns"
			: "returning a pointer to the local '%.*s'; it dangles when the function returns",
			(int)sym->len, sym->name);
}

static int inc_target_ok (Sema *s, uint32_t idx, uint32_t target, uint8_t target_kind)
{
	if (target_kind != NODE_ID && target_kind != NODE_DEREF
			&& target_kind != NODE_INDEX && target_kind != NODE_DOT) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operand of '%s' must be a variable",
				s->ast->nodes[idx].type == NODE_INC ? "++" : "--");
		return 0;
	}
	if (target_kind == NODE_DOT) {
		ASTNode *dot_left = s->ast->nodes + s->ast->nodes[target].child;

		if (dot_left->type == NODE_ID) {
			uint32_t sym = sema_lookup(s, dot_left->str, dot_left->len);

			if (sym != NO_SYMBOL) {
				TypeId ct = s->table.symbols[sym].type;

				if (type_kind(ct) == TK_ARRAY || type_kind(ct) == TK_SLICE) {
					error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
							"operand of '%s' must be a variable",
							s->ast->nodes[idx].type == NODE_INC ? "++" : "--");
					return 0;
				}
			}
		}
	}
	return 1;
}

static int inc_dec_class (Sema *s, uint32_t idx, uint32_t target,
		TypeId type, uint8_t op)
{
	TypeId cls = type_canon(type_unconst_of(type));
	uint32_t method = class_op_node(s, cls, op);

	if (method == NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no operator '%s'", type_display_name(cls), op_spelling(op));
		return 0;
	}
	if (is_tmpl_decl(s, method)) {
		uint32_t chosen = method;
		int picked = sema_resolve_op(s, cls, op, NULL, 0, 1, &chosen, idx);
		if (picked == 4) return 0;
		if (picked >= 2) {
			sema_report_op_overload(s, idx, op, picked);
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return 0;
		}
		method = chosen;
	}
	check_op_visibility(s, method, idx);
	TypeId op_type = sema_op_call(s, idx, target, NO_NODE, method);

	s->ast->nodes[idx].data_type = op_type;
	return 1;
}

static int inc_dec_scalar_ok (Sema *s, uint32_t idx, TypeId type)
{
	if (type == TYPE_VOID) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operator cannot be applied to a value of type void");
		return 0;
	}
	if (type_ptr_repr(type) != TYPE_ERROR
			&& type_unconst_of(types[type_ptr_repr(type)].base) == TYPE_VOID) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"pointer arithmetic on 'ptr void' is not allowed");
		return 0;
	}
	return 1;
}

static void mark_inc_dec_write (Sema *s, uint32_t idx, uint32_t target,
		uint8_t target_kind, TypeId type)
{
	warn_unassigned(s, target, type);
	mark_read(s, target);
	mark_assigned(s, target);
	set_null_state(s, target, target_kind, 0);
	if (target_kind == NODE_ID) sym_write(s, s->ast->nodes[target].sym, idx);
	agg_store(s, target, idx);
}

static void inc_dec_set_type (Sema *s, uint32_t idx, TypeId type)
{
	if (type != TYPE_ERROR && type_is_aggregate(type)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"operator cannot be applied to a value of type %s",
				type_display_name(type));
		type = TYPE_ERROR;
	} else if (type == TYPE_ERROR || (type != TYPE_VOID
			&& type_ptr_repr(type) == TYPE_ERROR)) {
		s->ast->nodes[idx].data_type = type;
		return;
	} else if (!inc_dec_scalar_ok(s, idx, type)) {
		type = TYPE_ERROR;
	}
	s->ast->nodes[idx].data_type = type;
}

void check_inc_dec (Sema *s, uint32_t idx)
{
	uint32_t target = s->ast->nodes[idx].child;
	uint8_t target_kind = s->ast->nodes[target].type;

	if (!inc_target_ok(s, idx, target, target_kind)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return;
	}

	TypeId type = check_lvalue(s, target);
	check_const_write(s, target, type);

	if (target_kind == NODE_DOT && s->ast->nodes[target].type != NODE_DOT) {
		reject_place(s, idx, NO_NODE,
				s->ast->nodes[idx].type == NODE_INC ? "operand of '++'" : "operand of '--'");
		return;
	}
	mark_inc_dec_write(s, idx, target, target_kind, type);

	if (type != TYPE_ERROR && type_kind(type_canon(type_unconst_of(type))) == TK_CLASS) {
		uint8_t op = s->ast->nodes[idx].type == NODE_INC ? OP_INC : OP_DEC;

		if (!inc_dec_class(s, idx, target, type, op))
			s->ast->nodes[idx].data_type = TYPE_ERROR;
		return;
	}
	inc_dec_set_type(s, idx, type);
}
