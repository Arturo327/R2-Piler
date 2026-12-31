#include "sema/common.h"

static uint32_t target_root (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	while (n->type == NODE_CAST && n->child != NO_NODE)
		n = s->ast->nodes + n->child;
	if (n->type == NODE_DEREF && (n->flags & NODE_FLAG_REF)
			&& n->child != NO_NODE)
		n = s->ast->nodes + n->child;
	if (n->type != NODE_ID || n->sym == NO_SYMBOL) return NO_SYMBOL;
	return n->sym;
}

static TypeId target_class (TypeId type, int *is_ptr)
{
	TypeId value = type_canon(type_unconst_of(type));

	if (type_kind(value) == TK_CLASS) {
		*is_ptr = 0;
		return value;
	}
	TypeId ptr = type_ptr_repr(type);

	if (ptr == TYPE_ERROR) return TYPE_ERROR;
	value = type_canon(type_unconst_of(types[ptr].base));
	if (type_kind(value) != TK_CLASS) return TYPE_ERROR;
	*is_ptr = 1;
	return value;
}

static int target_const (TypeId type)
{
	TypeId repr = type_repr(type);

	if (type_is_const(type) || type_is_const(repr)) return 1;
	TypeId ptr = type_ptr_repr(type);

	return ptr != TYPE_ERROR && type_is_const(types[ptr].base);
}

static int is_lvalue (Sema *s, uint32_t idx)
{
	int type = s->ast->nodes[idx].type;

	return type == NODE_ID || type == NODE_DOT || type == NODE_INDEX || type == NODE_DEREF;
}

static uint32_t address_value (Sema *s, uint32_t value, TypeId cls)
{
	uint32_t root = target_root(s, value);
	uint32_t addr = sema_wrap_addr(s, value);

	s->ast->nodes[addr].data_type = type_ptr_to(cls);
	if (root != NO_SYMBOL) s->table.symbols[root].addressed = 1;
	agg_untrack_root(s, value);
	return addr;
}

static int drop_target (Sema *s, uint32_t idx, uint32_t *target, TypeId *cls, int *is_ptr_out)
{
	uint32_t t = s->ast->nodes[idx].child;
	TypeId type = check_expr(s, t);
	int is_ptr = 0;

	if (type == TYPE_ERROR) return 0;
	if (sema_target_is_param(s, t)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"the target of 'drop' cannot be a parameter");
		return 0;
	}
	if (target_const(type)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"the target of 'drop' cannot be const");
		return 0;
	}
	*cls = target_class(type, &is_ptr);
	*is_ptr_out = is_ptr;
	if (*cls == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"'drop' requires a class or a pointer to a class, not %s",
				type_display_name(type));
		return 0;
	}
	if (!is_ptr) {
		if (!is_lvalue(s, t)) {
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + t),
					"the target of 'drop' must be a variable, a field, an index or a dereference");
			return 0;
		}
		t = address_value(s, t, *cls);
		s->ast->nodes[idx].child = t;
	}
	*target = t;
	return 1;
}

static int reset_target (Sema *s, uint32_t idx, uint32_t *target, TypeId *cls, int *is_ptr_out)
{
	uint32_t t = (uint32_t)s->ast->nodes[idx].u64;
	TypeId type = check_expr(s, t);
	int is_ptr = 0;

	if (type == TYPE_ERROR) return 0;
	if (!is_lvalue(s, t)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + t),
				"the target of 'reset' must be a variable, a field, an index or a dereference");
		return 0;
	}
	if (target_const(type)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"the target of 'reset' cannot be const");
		return 0;
	}
	*cls = target_class(type, &is_ptr);
	*is_ptr_out = is_ptr;
	if (*cls == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"'reset' requires a class or a pointer to a class, not %s",
				type_display_name(type));
		return 0;
	}
	*target = is_ptr ? t : address_value(s, t, *cls);
	return 1;
}

void check_drop (Sema *s, uint32_t idx)
{
	uint32_t target;
	TypeId cls;
	int is_ptr = 0;

	if (!drop_target(s, idx, &target, &cls, &is_ptr)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return;
	}
	uint32_t destroy = class_destroy_node(s, cls);

	if (destroy == NO_NODE && !(is_ptr && types[cls].has_vtable)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no destructor; 'drop' is not available", type_display_name(cls));
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return;
	}
	s->ast->nodes[idx].child = target;
	s->ast->nodes[idx].sym = destroy == NO_NODE ? NO_SYMBOL
			: s->ast->nodes[destroy].sym;
	s->ast->nodes[idx].data_type = TYPE_VOID;
}

static int check_reset_args (Sema *s, uint32_t idx, TypeId cls, uint32_t *init, uint32_t *args)
{
	if (*init == NO_NODE) {
		for (uint32_t a = *args; a != NO_NODE; a = s->ast->nodes[a].next_bro)
			check_expr(s, a);
		return 1;
	}
	ASTNode call = {0};

	call.type = NODE_FN_CALL;
	call.child = *args;
	call.str = (char *)types[cls].name;
	call.len = types[cls].len;
	call.sym = NO_SYMBOL;
	call.type_node = NO_TYPE_NODE;
	call.tmpl = s->ast->nodes[idx].tmpl;
	call.line = s->ast->nodes[idx].line;
	call.col = s->ast->nodes[idx].col;

	uint32_t call_idx = sema_new_node(s, &call);
	uint32_t chosen = *init;
	int picked = sema_resolve_init(s, call_idx, cls, &chosen);

	if (picked == 4) return 0;
	if (picked >= 2) {
		sema_report_init_overload(s, idx, cls, picked);
		return 0;
	}
	*init = chosen;
	check_ctor_args(s, call_idx, chosen);
	if (picked == 1) sema_pre_args_clear(s);
	*args = s->ast->nodes[call_idx].child;
	return 1;
}

void check_reset (Sema *s, uint32_t idx)
{
	uint32_t target;
	TypeId cls;
	int is_ptr = 0;
	uint32_t args = s->ast->nodes[idx].child;

	if (!reset_target(s, idx, &target, &cls, &is_ptr)) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return;
	}
	uint32_t destroy = class_destroy_node(s, cls);
	uint32_t init = class_init_node(s, cls);

	if (destroy == NO_NODE && !(is_ptr && types[cls].has_vtable))
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no destructor; 'reset' is not available", type_display_name(cls));
	if (init == NO_NODE)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "class '%s' has no initializer; 'reset' is not available", type_display_name(cls));

	if (!check_reset_args(s, idx, cls, &init, &args)
			|| (destroy == NO_NODE && !(is_ptr && types[cls].has_vtable))
			|| init == NO_NODE) {
		s->ast->nodes[idx].data_type = TYPE_ERROR;
		return;
	}
	s->ast->nodes[target].next_bro = args;
	s->ast->nodes[idx].child = target;
	s->ast->nodes[idx].u64 = s->ast->nodes[init].sym;
	s->ast->nodes[idx].sym = destroy == NO_NODE ? NO_SYMBOL
			: s->ast->nodes[destroy].sym;
	s->ast->nodes[idx].data_type = TYPE_VOID;
}
