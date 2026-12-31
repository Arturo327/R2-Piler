#include "sema/common.h"
#include "sema/expr_internal.h"
#include "sema/tmpl.h"

#include <stdio.h>
#include <string.h>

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
			type_display_name(fn->owner));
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
				type_display_name(arg_type), type_display_name(want));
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
	int picked = sema_resolve_op(s, cls, op, &arg, 1, 1, &method, idx);

	if (picked == 4) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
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
	uint32_t count = args == NO_NODE ? 0u : 1u;
	int picked = sema_resolve_op(s, cls, op, count ? &args : NULL, count, 0, &chosen, idx);

	if (picked == 4) return -1;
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
	if (method != NO_NODE && (args != NO_NODE || is_tmpl_decl(s, method))) {
		picked = resolve_op_method(s, idx, cls, op, args, &method);
		if (picked < 0) return TYPE_ERROR;
	}
	if (method == NO_NODE && (op == OP_EQ || op == OP_NE)
			&& class_compare_fallback(s, idx, receiver, args, cls, op, &checked))
		return s->ast->nodes[idx].data_type;
	if (method == NO_NODE) {
		const char *qual = unary_canon(op) ? "unary " : "";

		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no %soperator '%s'", type_display_name(cls), qual, op_spelling(op));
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
					" operator '!=', '==' or '!'", type_display_name(cls));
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
			"class '%s' has no method '%.*s'", type_display_name(mc->cls),
			(int)mc->len, mc->name);
	return -1;
}

static int method_receiver (Sema *s, MethodCall *mc, uint32_t owner, uint32_t *out)
{
	*out = NO_NODE;
	if (!class_fn_has_self(s, mc->method)) {
		if (!expr_has_effect(s, mc->base)) return 1;
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + mc->base), "the receiver of an associated function cannot have side effects");
		return 0;
	}
	reject_const_receiver(s, mc->base, mc->base_type, "method");
	uint32_t receiver = adapt_receiver(s, mc->base, mc->base_type, owner);

	if (receiver == NO_NODE) return 0;
	sema_pre_arg_add(s, receiver, type_ptr_to(owner));
	*out = receiver;
	return 1;
}

static TypeId dispatch_method (Sema *s, uint32_t idx, MethodCall *mc)
{
	uint32_t sym = s->ast->nodes[mc->method].sym;
	TypeId owner = (TypeId)s->table.symbols[sym].owner;
	uint32_t receiver;

	if (reject_special_call(s, mc->dot, sym)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	check_method_visibility(s, sym, mc->dot);
	if (!method_receiver(s, mc, owner, &receiver)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	s->ast->nodes[idx].str = mc->name;
	s->ast->nodes[idx].len = mc->len;
	TypeId result = finish_method_call(s, idx, sym, receiver, mc->args);

	if (!mc->is_super && s->ast->nodes[mc->method].vslot)
		s->ast->nodes[idx].vslot = s->ast->nodes[mc->method].vslot;
	if (!mc->is_super && receiver != NO_NODE) {
		uint32_t ret = s->ast->nodes[s->ast->nodes[mc->method].child].next_bro;

		if (self_return_decl(s, mc->method, owner)
				&& s->ast->nodes[ret].data_type == type_ptr_to(owner)
				&& s->ast->nodes[ret].child == NO_NODE) {
			TypeId ptr = type_ptr_to(mc->cls);

			if (ptr != TYPE_ERROR) {
				s->ast->nodes[idx].data_type = ptr;
				return ptr;
			}
		}
	}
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

static void check_ctor_no_init (Sema *s, uint32_t idx, TypeId cls)
{
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no initializer; '%.*s(...)' cannot take arguments", type_display_name(cls), (int)s->ast->nodes[idx].len, s->ast->nodes[idx].str);
	for (uint32_t a = s->ast->nodes[idx].child; a != NO_NODE; ) {
		uint32_t next = s->ast->nodes[a].next_bro;

		check_expr(s, a);
		a = next;
	}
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
		if (picked == 4) {
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
		if (picked >= 2) {
			sema_report_init_overload(s, idx, cls, picked);
			s->ast->nodes[idx].data_type = TYPE_ERROR;
			return TYPE_ERROR;
		}
		init = chosen;
		check_ctor_args(s, idx, init);
		if (picked == 1) sema_pre_args_clear(s);
	} else if (argc) check_ctor_no_init(s, idx, cls);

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

