#include "sema/common.h"

#include <string.h>

#define MAX_PARAMS 255

static void check_statement (Sema *s, uint32_t idx);
static int stmt_terminates (Sema *s, uint32_t idx);
static int jump_exits_loop (Sema *s, uint32_t idx, uint32_t depth);

static void check_block_body (Sema *s, uint32_t idx)
{
	uint32_t stmt = s->ast->nodes[idx].child;
	int dead = 0;

	while (stmt != NO_NODE) {
		uint32_t next = s->ast->nodes[stmt].next_bro;

		if (dead) {
			error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + stmt),
					"code will never be executed");
			dead = 0;
		}
		check_statement(s, stmt);
		if (next != NO_NODE && stmt_terminates(s, stmt)) dead = 1;
		stmt = next;
	}
}

static void warn_dead_write (Sema *s, Symbol *sym, uint32_t node)
{
	error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + node),
			"value assigned to '%.*s' is not used", (int)sym->len, sym->name);
}

static void warn_dead_writes (Sema *s, uint32_t idx, Symbol *sym)
{
	for (uint32_t i = 0; i < s->dead_count; i++)
		if (s->dead[i].sym == idx)
			warn_dead_write(s, sym, s->dead[i].node);

	if (sym->pending_write && !sym->addressed)
		warn_dead_write(s, sym, sym->write_node);
}

static void warn_unused (Sema *s, uint32_t idx, Symbol *sym)
{
	if (sym->kind != SYMBOL_VAR && sym->kind != SYMBOL_PARAM) return;

	if (sym->read) {
		warn_dead_writes(s, idx, sym);
		return;
	}
	if (sym->name[0] == '_') return;

	ErrorLoc loc = { .line = sym->line, .col = sym->col, .len = sym->len };

	error_report(s->err, ERR_WARNING, loc, "unused %s '%.*s'",
			sym->kind == SYMBOL_PARAM ? "parameter" : "variable",
			(int)sym->len, sym->name);
}

static void pop_scope (Sema *s, uint32_t mark)
{
	for (uint32_t i = mark; i < s->table.act_count; i++) {
		uint32_t sym_idx = s->table.active[i];
		Symbol *sym = s->table.symbols + sym_idx;

		warn_unused(s, sym_idx, sym);
		sema_pop_places(s, sym_idx, sym);
	}

	symtab_pop_scope(&s->table, mark);
}

static void check_block (Sema *s, uint32_t idx)
{
	uint32_t mark = s->table.act_count;
	s->depth++;

	check_block_body(s, idx);

	s->depth--;
	pop_scope(s, mark);
}

static void check_self_params (Sema *s, uint32_t idx)
{
	if (s->ast->nodes[idx].flags & NODE_FLAG_METHOD) return;
	uint32_t p = s->ast->nodes[s->ast->nodes[idx].child].child;
	while (p != NO_NODE) {
		if (s->ast->nodes[p].flags & NODE_FLAG_SELF)
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + p), "'self' is only valid as the first parameter of a method");
		p = s->ast->nodes[p].next_bro;
	}
}

static uint32_t declare_params (Sema *s, uint32_t args)
{
	uint32_t param = s->ast->nodes[args].child;
	uint32_t count = 0;
	while (param != NO_NODE) {
		ASTNode *p = s->ast->nodes + param;
		int by_ref = (p->flags & NODE_FLAG_REF_LOWERED) != 0;
		uint32_t next = p->next_bro;
		uint32_t sym = sema_declare(s, param, SYMBOL_PARAM, p->data_type);

		s->table.symbols[sym].by_ref = by_ref;
		count++;
		param = next;
	}
	return count;
}

static void append_self_return (Sema *s, uint32_t body)
{
	uint32_t last = s->ast->nodes[body].child;
	ASTNode raw = {0};

	if (last != NO_NODE)
		while (s->ast->nodes[last].next_bro != NO_NODE)
			last = s->ast->nodes[last].next_bro;
	uint32_t value = make_self_id(s, body);
	raw.type = NODE_RET;
	raw.child = value;
	raw.next_bro = NO_NODE;
	raw.line = s->ast->nodes[body].line;
	raw.col = s->ast->nodes[body].col;
	uint32_t ret = sema_new_node(s, &raw);
	if (last == NO_NODE) s->ast->nodes[body].child = ret;
	else s->ast->nodes[last].next_bro = ret;
}

void check_fn_dec (Sema *s, uint32_t idx)
{
	resolve_fn_types(s, idx);
	if (s->ast->nodes[idx].flags & NODE_FLAG_IMPORTED) {
		check_signature_types(s, idx, 0);
		check_export_fn(s, idx);
		return;
	}
	check_signature_types(s, idx, 0);
	check_export_fn(s, idx);
	check_self_params(s, idx);
	if (!(s->ast->nodes[idx].flags & NODE_FLAG_METHOD))
		check_main_signature(s, idx);
	uint32_t args = s->ast->nodes[idx].child;
	uint32_t ret = s->ast->nodes[args].next_bro;
	uint32_t body = s->ast->nodes[ret].next_bro;

	uint32_t mark = s->table.act_count;
	s->depth++;
	s->curr_ret = s->ast->nodes[ret].data_type;
	s->curr_ret_list = ret;
	uint32_t saved_fn = s->curr_fn;

	s->curr_fn = s->ast->nodes[idx].sym;
	uint32_t count = declare_params(s, args);
	if (count > MAX_PARAMS)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "too many parameters (max %d)", MAX_PARAMS);
	maybe_inject_base_init(s, idx);
	if (method_returns_self(s) && !stmt_guarantees(s, body, 0))
		append_self_return(s, body);
	check_block_body(s, body);
	s->curr_fn = saved_fn;

	if (s->curr_ret != TYPE_VOID && s->curr_ret != TYPE_ERROR
			&& !stmt_guarantees(s, body, 0))
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx), "function may reach the end without returning");
	s->depth--;
	pop_scope(s, mark);
}

void check_extern_fn (Sema *s, uint32_t idx)
{
	resolve_fn_types(s, idx);
	check_signature_types(s, idx, 1);
	ASTNode *n = s->ast->nodes + idx;
	uint32_t count = 0;

	if (n->len == 4 && memcmp(n->str, "main", 4) == 0)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'main' cannot be declared extern");

	for (uint32_t param = s->ast->nodes[n->child].child; param != NO_NODE;
			param = s->ast->nodes[param].next_bro)
		count++;
	if (count > MAX_PARAMS)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"too many parameters (max %d)", MAX_PARAMS);
}

static void check_scoped_statement (Sema *s, uint32_t idx)
{
	uint32_t mark = s->table.act_count;
	s->depth++;

	check_statement(s, idx);

	s->depth--;
	pop_scope(s, mark);
}

static void check_body (Sema *s, uint32_t idx)
{
	if (s->ast->nodes[idx].type == NODE_BLOCK) {
		check_statement(s, idx);
		return;
	}

	check_scoped_statement(s, idx);
}

static int const_cond_value (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	if (n->type == NODE_CAST)
		return const_cond_value(s, n->child);

	switch (n->type)
	{
	case NODE_LIT_i64: return n->i64 != 0 ? 1 : 0;
	case NODE_LIT_u64: return n->u64 != 0 ? 1 : 0;
	case NODE_LIT_CHAR: return n->chr != 0 ? 1 : 0;
	case NODE_LIT_FLOAT: {
		double v;

		memcpy(&v, &n->u64, sizeof(v));
		return v != 0.0 ? 1 : 0;
	}
	case NODE_LIT_NULL: return 0;
	default: return -1;
	}
}

int check_cond (Sema *s, uint32_t cond, int alw_err)
{
	TypeId type = check_expr(s, cond);

	type = sema_truth_value(s, cond, type);
	if (((type == TYPE_VOID && s->ast->nodes[cond].type != NODE_EMPTY) || type == TYPE_STR)
			|| (type != TYPE_ERROR && type_is_aggregate(type)))
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + cond),
				"expression with resulting type %s is not valid as a condition",
				type_display_name(type));
	finalize_type(s, cond, type);

	int v = const_cond_value(s, cond);
	if (v == 0 || (alw_err && v > 0)) error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + cond),
			"condition is always %s", v ? "true" : "false");
	return v;
}

static int check_elif_chain (Sema *s, uint32_t idx, uint8_t *snap, uint8_t *acc, uint32_t mark)
{
	int has_else = 0;

	while (idx != NO_NODE) {
		ASTNode *n = s->ast->nodes + idx;
		uint32_t body = n->child;

		sema_clear_pending(s);
		if (n->type == NODE_ELIF) {
			body = s->ast->nodes[n->child].next_bro;
			check_cond(s, n->child, 1);
		} else {
			has_else = 1;
		}
		check_body(s, body);

		if (!stmt_guarantees(s, body, 0))
			symtab_intersect_flags(&s->table, acc, mark);
		sema_load_flags(s, snap, mark);
		idx = s->ast->nodes[idx].next_bro;
	}

	return has_else;
}

static void check_if (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t cond = n->child;
	uint32_t body = s->ast->nodes[cond].next_bro;
	int cv = check_cond(s, cond, 1);

	uint32_t mark = s->table.act_count;
	uint8_t *snap = sema_flags_push(s, (size_t)mark * 2);
	uint8_t *acc = snap + mark;

	memset(acc, 1, mark);
	if (cv == 1) {
		check_body(s, body);
		symtab_save_flags(&s->table, snap, mark);
		check_elif_chain(s, s->ast->nodes[body].next_bro, snap, acc, mark);
		sema_load_flags(s, snap, mark);
		sema_flags_pop(s, (size_t)mark * 2);
		return;
	}

	symtab_save_flags(&s->table, snap, mark);
	sema_clear_pending(s);
	check_body(s, body);
	if (!stmt_guarantees(s, body, 0))
		symtab_save_flags(&s->table, acc, mark);
	sema_load_flags(s, snap, mark);

	if (!check_elif_chain(s, s->ast->nodes[body].next_bro, snap, acc, mark))
		symtab_intersect_flags(&s->table, acc, mark);
	sema_load_flags(s, acc, mark);
	sema_flags_pop(s, (size_t)mark * 2);
}

static void check_loop_jump (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	const char *kw = n->type == NODE_BREAK ? "break" : "continue";
	uint64_t level = n->u64;
	uint32_t limit = s->in_defer ? s->loop_depth - s->defer_loop_base : s->loop_depth;

	n->data_type = TYPE_VOID;
	if (level == 0) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'%s 0' is invalid; the loop level must be at least 1", kw);
		return;
	}
	if (level <= limit) return;
	if (s->in_defer) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'%s %llu' exceeds the %u enclosing loop%s of the 'defer' body",
				kw, (unsigned long long)level, limit,
				limit == 1 ? "" : "s");
		return;
	}
	if (s->loop_depth == 0)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'%s' is only valid inside a loop", kw);
	else error_report(s->err, ERR_ERROR, node_loc(n),
			"'%s %llu' exceeds the %u enclosing loop%s", kw,
			(unsigned long long)level, s->loop_depth,
			s->loop_depth == 1 ? "" : "s");
}

static void check_loop_else (Sema *s, uint32_t els, uint32_t body, uint8_t *snap, uint32_t mark)
{
	if (els == NO_NODE) return;

	sema_clear_pending(s);
	check_body(s, s->ast->nodes[els].child);
	if (jump_exits_loop(s, body, 1)) {
		symtab_intersect_flags(&s->table, snap, mark);
		sema_load_flags(s, snap, mark);
	}
}

static void check_while (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t cond = n->child;
	uint32_t body = s->ast->nodes[cond].next_bro;
	uint32_t els = s->ast->nodes[body].next_bro;

	check_cond(s, cond, 0);
	sema_clear_pending(s);

	uint32_t mark = s->table.act_count;
	uint8_t *snap = sema_flags_push(s, (size_t)mark);

	symtab_save_flags(&s->table, snap, mark);
	s->loop_depth++;
	check_body(s, body);
	s->loop_depth--;
	symtab_intersect_flags(&s->table, snap, mark);
	sema_load_flags(s, snap, mark);
	check_loop_else(s, els, body, snap, mark);
	sema_flags_pop(s, (size_t)mark);
}

static void check_do_while (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t cond = n->child;
	uint32_t body = s->ast->nodes[cond].next_bro;
	uint32_t els = s->ast->nodes[body].next_bro;

	uint32_t mark = s->table.act_count;
	uint8_t *snap = sema_flags_push(s, (size_t)mark);

	symtab_save_flags(&s->table, snap, mark);
	sema_clear_pending(s);
	s->loop_depth++;
	check_body(s, body);
	s->loop_depth--;
	sema_clear_pending(s);
	check_cond(s, cond, 0);
	symtab_intersect_flags(&s->table, snap, mark);
	sema_load_flags(s, snap, mark);
	check_loop_else(s, els, body, snap, mark);
	sema_flags_pop(s, (size_t)mark);
}

static void check_for (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t init = n->child;
	uint32_t cond = s->ast->nodes[init].next_bro;
	uint32_t updt = s->ast->nodes[cond].next_bro;
	uint32_t body = s->ast->nodes[updt].next_bro;
	uint32_t els = s->ast->nodes[body].next_bro;

	uint32_t mark = s->table.act_count;
	s->depth++;

	check_statement(s, init);
	check_cond(s, cond, 0);
	sema_clear_pending(s);

	uint32_t body_mark = s->table.act_count;
	uint8_t *snap = sema_flags_push(s, (size_t)body_mark);

	symtab_save_flags(&s->table, snap, body_mark);
	s->loop_depth++;
	check_body(s, body);
	s->loop_depth--;
	s->place_count = 0;
	uint8_t kind = s->ast->nodes[updt].type;

	if (kind == NODE_INC || kind == NODE_DEC) check_inc_dec(s, updt);
	else if (kind == NODE_BLOCK) check_statement(s, updt);
	else finalize_type(s, updt, check_expr(s, updt));

	symtab_intersect_flags(&s->table, snap, body_mark);
	sema_load_flags(s, snap, body_mark);
	check_loop_else(s, els, body, snap, body_mark);
	sema_flags_pop(s, (size_t)body_mark);

	s->depth--;
	pop_scope(s, mark);
}

static uint32_t switch_value_count (Sema *s, uint32_t cond)
{
	uint32_t count = 0;
	uint32_t clause = s->ast->nodes[cond].next_bro;

	while (clause != NO_NODE) {
		ASTNode *c = s->ast->nodes + clause;
		uint32_t v = c->child;

		while (v != NO_NODE && s->ast->nodes[v].type != NODE_BLOCK) {
			count++;
			v = s->ast->nodes[v].next_bro;
		}
		clause = c->next_bro;
	}
	return count;
}

static uint32_t case_body (Sema *s, uint32_t clause)
{
	uint32_t v = s->ast->nodes[clause].child;

	while (v != NO_NODE && s->ast->nodes[v].type != NODE_BLOCK)
		v = s->ast->nodes[v].next_bro;
	return v;
}

static uint32_t check_case_value (Sema *s, uint32_t pos, TypeId type, uint64_t *seen, uint32_t *nseen)
{
	TypeId vt = check_expr(s, pos);
	ASTNode *n = s->ast->nodes + pos;

	if (vt == TYPE_ERROR) return pos;

	uint64_t bits;
	if (!lit_node_bits(s, n, &bits)) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"case value must be a constant expression");
		return pos;
	}

	int ok;
	uint32_t cast = force_cast(s, pos, vt, type, &ok);

	if (!ok) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + pos),
				"case value of type %s does not match the switch type %s;"
				" use an explicit cast with 'as'",
				type_display_name(vt), type_display_name(type));
		return pos;
	}
	n = s->ast->nodes + cast;
	if (!lit_node_bits(s, n, &bits)) return cast;

	for (uint32_t i = 0; i < *nseen; i++) {
		if (seen[i] == bits) {
			error_report(s->err, ERR_ERROR, node_loc(n),
					"duplicate case value");
			return cast;
		}
	}
	seen[(*nseen)++] = bits;
	return cast;
}

static void check_case_clause (Sema *s, uint32_t clause, TypeId type, uint64_t *seen, uint32_t *nseen)
{
	uint32_t v = s->ast->nodes[clause].child;
	uint32_t prev = NO_NODE;

	if (v == NO_NODE || s->ast->nodes[v].type == NODE_BLOCK) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + clause),
				"case requires at least one value");
		return;
	}
	while (v != NO_NODE && s->ast->nodes[v].type != NODE_BLOCK) {
		uint32_t next = s->ast->nodes[v].next_bro;
		uint32_t nv = check_case_value(s, v, type, seen, nseen);

		if (nv != v) {
			if (prev == NO_NODE) s->ast->nodes[clause].child = nv;
			else s->ast->nodes[prev].next_bro = nv;
			s->ast->nodes[nv].next_bro = next;
		}
		prev = nv;
		v = next;
	}
}

static void check_switch_body (Sema *s, uint32_t body, uint8_t *snap, uint8_t *acc, uint32_t mark)
{
	sema_clear_pending(s);
	check_body(s, body);
	if (!stmt_guarantees(s, body, 0))
		symtab_intersect_flags(&s->table, acc, mark);
	sema_load_flags(s, snap, mark);
}

static void check_switch_clauses (Sema *s, uint32_t idx, TypeId type)
{
	uint32_t cond = s->ast->nodes[idx].child;
	uint32_t mark = s->table.act_count;
	uint8_t *snap = sema_flags_push(s, (size_t)mark * 2);
	uint8_t *acc = snap + mark;
	uint64_t *seen = arena_alloc(s->arena, sizeof(uint64_t) * (switch_value_count(s, cond) + 1));
	uint32_t nseen = 0;
	uint32_t clause = s->ast->nodes[cond].next_bro;
	int has_default = 0;

	memset(acc, 1, mark);
	symtab_save_flags(&s->table, snap, mark);

	while (clause != NO_NODE) {
		ASTNode *c = s->ast->nodes + clause;
		uint32_t body;

		if (c->type == NODE_DEFAULT) {
			if (has_default)
				error_report(s->err, ERR_ERROR, node_loc(c), "duplicate default clause");
			has_default = 1;
			body = c->child;
		} else {
			check_case_clause(s, clause, type, seen, &nseen);
			body = case_body(s, clause);
		}
		check_switch_body(s, body, snap, acc, mark);
		clause = s->ast->nodes[clause].next_bro;
	}

	if (!has_default)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"switch requires a 'default' clause");
	sema_load_flags(s, acc, mark);
	sema_flags_pop(s, (size_t)mark * 2);
}

static void check_switch (Sema *s, uint32_t idx)
{
	uint32_t cond = s->ast->nodes[idx].child;
	TypeId type = finalize_type(s, cond, check_expr(s, cond));

	TypeKind kind = type_kind(type_repr(type));
	if (type != TYPE_ERROR && !(kind == TK_INT || kind == TK_ENUM)) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + cond),
				"expression of type %s cannot be switched on",
				type_display_name(type));
		type = TYPE_ERROR;
	}
	check_switch_clauses(s, idx, type);
}

static uint32_t ret_value_type (Sema *s, uint32_t idx, uint32_t val, TypeId ret)
{
	TypeId val_type = check_expr_expect(s, val, ret);

	if (val_type == TYPE_ERROR || ret == TYPE_ERROR || val_type == ret)
		return val;
	if (sema_array_slice_compat(val_type, ret)) return val;

	int ok;
	uint32_t cast = force_cast(s, val, val_type, ret, &ok);
	if (ok) return cast;

	const char *hint = val_type == TYPE_VOID
			? "a void value cannot be used here"
			: "use an explicit cast with 'as'";

	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"cannot return %s from a function returning %s; %s",
			type_display_name(val_type), type_display_name(ret), hint);
	return cast;
}

static void check_bare_return (Sema *s, uint32_t idx, uint32_t count)
{
	ASTNode *n = s->ast->nodes + idx;

	if (count > 1)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"missing return values: this function returns %u values", count);
	else if (s->curr_ret != TYPE_VOID && s->curr_ret != TYPE_ERROR)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"missing return value of type %s", type_display_name(s->curr_ret));
}

static void check_single_return (Sema *s, uint32_t idx, TypeId ret)
{
	uint32_t val = s->ast->nodes[idx].child;

	if (ret == TYPE_VOID) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
				"function returning void cannot return a value");
		check_expr(s, val);
		return;
	}

	uint32_t cast = ret_value_type(s, idx, val, ret);

	s->ast->nodes[idx].child = cast;
	warn_stack_return(s, cast, ret);
}

static void check_multi_return (Sema *s, uint32_t idx, uint32_t list, uint32_t count)
{
	uint32_t val = s->ast->nodes[idx].child;
	uint32_t prev = NO_NODE;
	uint32_t i = 0;

	while (val != NO_NODE) {
		uint32_t next = s->ast->nodes[val].next_bro;

		if (i < count) {
			TypeId rt = list == NO_NODE ? (i == 0 ? s->curr_ret : TYPE_ERROR)
					: s->ast->nodes[ast_ret_at(s->ast, list, i)].data_type;
			uint32_t cast = ret_value_type(s, idx, val, rt);

			if (prev == NO_NODE) s->ast->nodes[idx].child = cast;
			else s->ast->nodes[prev].next_bro = cast;
			val = cast;
			warn_stack_return(s, val, rt);
		} else {
			check_expr(s, val);
		}
		prev = val;
		val = next;
		i++;
	}

	if (i == count) return;
	if (count == 1) error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"this function returns 1 value, but %u were returned", i);
	else error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + idx),
			"this function returns %u values, but %u were returned", count, i);
}

static void check_return (Sema *s, uint32_t idx)
{
	uint32_t list = s->curr_ret_list;
	uint32_t count = list == NO_NODE ? 1 : ast_ret_count(s->ast, list);
	uint32_t first = s->ast->nodes[idx].child;

	if (first == NO_NODE) {
		if (method_returns_self(s)) {
			uint32_t self = make_self_id(s, idx);

			s->ast->nodes[idx].child = self;
			check_single_return(s, idx, s->curr_ret);
			return;
		}
		check_bare_return(s, idx, count);
		return;
	}
	if (count == 1 && s->ast->nodes[first].next_bro == NO_NODE) {
		check_single_return(s, idx, s->curr_ret);
		return;
	}
	check_multi_return(s, idx, list, count);
}

static int is_super_call_stmt (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	return n->type == NODE_FN_CALL && !(n->flags & NODE_FLAG_INDIRECT)
			&& n->str && n->len == 5 && memcmp(n->str, "super", 5) == 0;
}

int sr_exit_without_super (Sema *s, uint32_t idx);

static int block_guarantees (Sema *s, uint32_t idx, int super_mode)
{
	uint32_t stmt = s->ast->nodes[idx].child;
	while (stmt != NO_NODE) {
		if (super_mode && sr_exit_without_super(s, stmt)) return 0;
		if (stmt_guarantees(s, stmt, super_mode)) return 1;
		if (super_mode && stmt_terminates(s, stmt)) return 0;
		stmt = s->ast->nodes[stmt].next_bro;
	}
	return 0;
}

static int if_guarantees (Sema *s, uint32_t idx, int super_mode)
{
	uint32_t then_body = s->ast->nodes[s->ast->nodes[idx].child].next_bro;
	uint32_t branch = s->ast->nodes[then_body].next_bro;
	int has_else = 0;
	int cc = const_cond_value(s, s->ast->nodes[idx].child);

	if (super_mode && cc == 1) return stmt_guarantees(s, then_body, super_mode);
	if ((cc != 0 || !super_mode) && !stmt_guarantees(s, then_body, super_mode)) return 0;

	while (branch != NO_NODE) {
		ASTNode *b = s->ast->nodes + branch;
		uint32_t body = (b->type == NODE_ELIF)
				? s->ast->nodes[b->child].next_bro : b->child;
		int ec = super_mode && b->type == NODE_ELIF
				? const_cond_value(s, b->child) : -1;

		if (ec == 0) { branch = b->next_bro; continue; }
		if (!stmt_guarantees(s, body, super_mode)) return 0;
		if (ec == 1) return 1;
		if (b->type == NODE_ELSE) has_else = 1;
		branch = b->next_bro;
	}
	return has_else;
}

static int switch_guarantees (Sema *s, uint32_t idx, int super_mode)
{
	uint32_t cond = s->ast->nodes[idx].child;
	uint32_t clause = s->ast->nodes[cond].next_bro;
	int has_default = 0;

	while (clause != NO_NODE) {
		ASTNode *c = s->ast->nodes + clause;
		uint32_t body = c->type == NODE_DEFAULT ? c->child : case_body(s, clause);

		if (!stmt_guarantees(s, body, super_mode)) return 0;
		if (c->type == NODE_DEFAULT) has_default = 1;
		clause = c->next_bro;
	}
	return has_default;
}

static uint32_t loop_body_index (Sema *s, uint32_t idx)
{
	uint32_t body = s->ast->nodes[idx].child;

	if (s->ast->nodes[idx].type == NODE_WHILE
			|| s->ast->nodes[idx].type == NODE_DO_WHILE)
		return s->ast->nodes[body].next_bro;
	for (int k = 0; k < 3; k++)
		body = s->ast->nodes[body].next_bro;
	return body;
}

static int jump_exits_loop (Sema *s, uint32_t idx, uint32_t depth)
{
	ASTNode *n = s->ast->nodes + idx;

	if (n->type == NODE_BREAK)
		return n->u64 >= depth;
	if (n->type == NODE_WHILE || n->type == NODE_DO_WHILE
			|| n->type == NODE_FOR) {
		uint32_t body = loop_body_index(s, idx);
		if (jump_exits_loop(s, body, depth + 1)) return 1;
		uint32_t els = s->ast->nodes[body].next_bro;
		return els != NO_NODE && jump_exits_loop(s, s->ast->nodes[els].child, depth);
	}

	for (uint32_t c = n->child; c != NO_NODE; c = s->ast->nodes[c].next_bro)
		if (jump_exits_loop(s, c, depth)) return 1;
	return 0;
}

static int loop_else_guarantees (Sema *s, uint32_t idx, int super_mode)
{
	uint32_t body = loop_body_index(s, idx);
	uint32_t els = s->ast->nodes[body].next_bro;

	return els != NO_NODE && stmt_guarantees(s, s->ast->nodes[els].child, super_mode);
}

static int while_guarantees_super (Sema *s, uint32_t idx)
{
	uint32_t body = loop_body_index(s, idx);

	if (const_cond_value(s, s->ast->nodes[idx].child) == 1
			&& stmt_guarantees(s, body, 1)) return 1;
	return !jump_exits_loop(s, body, 1) && loop_else_guarantees(s, idx, 1);
}

static int for_guarantees_super (Sema *s, uint32_t idx)
{
	uint32_t cond = s->ast->nodes[s->ast->nodes[idx].child].next_bro;
	uint32_t body = loop_body_index(s, idx);

	if ((s->ast->nodes[cond].type == NODE_EMPTY
			|| const_cond_value(s, cond) == 1)
			&& stmt_guarantees(s, body, 1)) return 1;
	return !jump_exits_loop(s, body, 1) && loop_else_guarantees(s, idx, 1);
}

static int stmt_super_guarantees (Sema *s, uint32_t idx, ASTNode *n)
{
	switch (n->type)
	{
	case NODE_BLOCK: return block_guarantees(s, idx, 1);
	case NODE_IF: return if_guarantees(s, idx, 1);
	case NODE_SWITCH: return switch_guarantees(s, idx, 1);
	case NODE_WHILE: return while_guarantees_super(s, idx);
	case NODE_DO_WHILE: {
		uint32_t body = loop_body_index(s, idx);

		return stmt_guarantees(s, body, 1)
				|| (!jump_exits_loop(s, body, 1)
				&& loop_else_guarantees(s, idx, 1));
	}
	case NODE_FOR: return for_guarantees_super(s, idx);
	default: return is_super_call_stmt(s, idx);
	}
}

int stmt_guarantees (Sema *s, uint32_t idx, int super_mode)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t cond;

	if (super_mode) return stmt_super_guarantees(s, idx, n);
	switch (n->type)
	{
	case NODE_RET: return 1;
	case NODE_BLOCK: return block_guarantees(s, idx, 0);
	case NODE_IF: return if_guarantees(s, idx, 0);
	case NODE_SWITCH: return switch_guarantees(s, idx, 0);
	case NODE_WHILE:
		return !jump_exits_loop(s, loop_body_index(s, idx), 1)
				&& (const_cond_value(s, n->child) == 1
				|| loop_else_guarantees(s, idx, 0));
	case NODE_DO_WHILE: {
		uint32_t body = loop_body_index(s, idx);
		return !jump_exits_loop(s, body, 1)
				&& (stmt_guarantees(s, body, 0)
				|| const_cond_value(s, n->child) == 1
				|| loop_else_guarantees(s, idx, 0));
	}
	case NODE_FOR:
		cond = s->ast->nodes[n->child].next_bro;
		return !jump_exits_loop(s, loop_body_index(s, idx), 1)
				&& (s->ast->nodes[cond].type == NODE_EMPTY
				|| const_cond_value(s, cond) == 1
				|| loop_else_guarantees(s, idx, 0));
	default: return 0;
	}
}

typedef struct SuperRange {
	uint8_t fall;
	uint8_t ret;
	uint8_t brk;
	uint8_t cont;
} SuperRange;

static uint8_t sr_add (uint8_t b, int ca)
{
	uint8_t out = 0;

	for (int cb = 0; cb < 3; cb++)
		if (b & (uint8_t)(1u << cb)) out |= (uint8_t)(1u << (ca + cb > 2 ? 2 : ca + cb));
	return out;
}

static uint8_t sr_compose (uint8_t a, uint8_t b)
{
	uint8_t out = 0;

	for (int ca = 0; ca < 3; ca++)
		if (a & (uint8_t)(1u << ca)) out |= sr_add(b, ca);
	return out;
}

static SuperRange sr_then (SuperRange a, SuperRange b)
{
	SuperRange out;

	out.fall = sr_compose(a.fall, b.fall);
	out.ret = (uint8_t)(a.ret | sr_compose(a.fall, b.ret));
	out.brk = (uint8_t)(a.brk | sr_compose(a.fall, b.brk));
	out.cont = (uint8_t)(a.cont | sr_compose(a.fall, b.cont));
	return out;
}

static void sr_union (SuperRange *a, SuperRange b)
{
	a->fall |= b.fall;
	a->ret |= b.ret;
	a->brk |= b.brk;
	a->cont |= b.cont;
}

static SuperRange sr_stmt (Sema *s, uint32_t idx);

static SuperRange sr_block (Sema *s, uint32_t idx)
{
	SuperRange acc = { 1, 0, 0, 0 };

	for (uint32_t st = s->ast->nodes[idx].child; st != NO_NODE;
			st = s->ast->nodes[st].next_bro)
		acc = sr_then(acc, sr_stmt(s, st));
	return acc;
}

static SuperRange sr_if (Sema *s, uint32_t idx)
{
	SuperRange out = { 0, 0, 0, 0 };
	uint32_t then_body = s->ast->nodes[s->ast->nodes[idx].child].next_bro;
	uint32_t branch = s->ast->nodes[then_body].next_bro;
	int cc = const_cond_value(s, s->ast->nodes[idx].child);
	int has_else = 0;

	if (cc == 1) return sr_stmt(s, then_body);
	if (cc != 0) sr_union(&out, sr_stmt(s, then_body));
	while (branch != NO_NODE) {
		ASTNode *b = s->ast->nodes + branch;
		uint32_t body = b->type == NODE_ELIF
				? s->ast->nodes[b->child].next_bro : b->child;
		int ec = b->type == NODE_ELIF ? const_cond_value(s, b->child) : -1;

		if (ec == 0) { branch = b->next_bro; continue; }
		sr_union(&out, sr_stmt(s, body));
		if (ec == 1) return out;
		if (b->type == NODE_ELSE) has_else = 1;
		branch = b->next_bro;
	}
	if (!has_else) out.fall |= 1;
	return out;
}

static SuperRange sr_switch (Sema *s, uint32_t idx)
{
	SuperRange out = { 0, 0, 0, 0 };
	uint32_t clause = s->ast->nodes[s->ast->nodes[idx].child].next_bro;
	int has_default = 0;

	while (clause != NO_NODE) {
		ASTNode *c = s->ast->nodes + clause;
		uint32_t body = c->type == NODE_DEFAULT ? c->child : case_body(s, clause);

		sr_union(&out, sr_stmt(s, body));
		if (c->type == NODE_DEFAULT) has_default = 1;
		clause = c->next_bro;
	}
	if (!has_default) out.fall |= 1;
	return out;
}

static SuperRange sr_loop_else (Sema *s, uint32_t body)
{
	SuperRange out = { 1, 0, 0, 0 };
	uint32_t els = s->ast->nodes[body].next_bro;

	if (els != NO_NODE) out = sr_stmt(s, s->ast->nodes[els].child);
	return out;
}

static SuperRange sr_loop_core (SuperRange br, SuperRange els, int cc, int is_do)
{
	uint8_t stage[5];
	uint8_t iter = (uint8_t)(br.fall | br.cont);
	SuperRange out = { 0, 0, 0, 0 };
	uint32_t k0 = cc == 1 ? 5u : (is_do ? 1u : 0u);
	uint32_t k1 = cc == 0 ? 1u : 5u;

	stage[0] = 1;
	for (uint32_t k = 1; k < 5; k++) stage[k] = sr_compose(stage[k - 1], iter);
	for (uint32_t k = k0; k < k1; k++) sr_union(&out, sr_then((SuperRange){ stage[k], 0, 0, 0 }, els));
	for (uint32_t k = cc == 0 ? 5u : 1u; k < 5; k++) {
		out.fall = (uint8_t)(out.fall | sr_compose(stage[k - 1], br.brk));
		out.ret = (uint8_t)(out.ret | sr_compose(stage[k - 1], br.ret));
	}
	return out;
}

static SuperRange sr_loop (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t body = loop_body_index(s, idx);
	int cc;

	if (n->type == NODE_FOR) {
		uint32_t cond = s->ast->nodes[n->child].next_bro;

		cc = s->ast->nodes[cond].type == NODE_EMPTY ? 1
				: const_cond_value(s, cond);
	} else cc = const_cond_value(s, n->child);
	SuperRange out = sr_loop_core(sr_stmt(s, body), sr_loop_else(s, body), cc,
			n->type == NODE_DO_WHILE);

	if (n->type == NODE_FOR) out = sr_then(sr_stmt(s, n->child), out);
	return out;
}

static SuperRange sr_stmt (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	SuperRange out = { 0, 0, 0, 0 };

	switch (n->type)
	{
	case NODE_BLOCK: return sr_block(s, idx);
	case NODE_IF: return sr_if(s, idx);
	case NODE_SWITCH: return sr_switch(s, idx);
	case NODE_WHILE: case NODE_DO_WHILE: case NODE_FOR: return sr_loop(s, idx);
	case NODE_RET: out.ret = 1; return out;
	case NODE_BREAK: out.brk = 1; return out;
	case NODE_CONTINUE: out.cont = 1; return out;
	default:
		out.fall = is_super_call_stmt(s, idx) ? 2 : 1;
		return out;
	}
}

int stmt_may_repeat_super (Sema *s, uint32_t idx)
{
	SuperRange r = sr_stmt(s, idx);
	int repeat = (r.fall & 4) || (r.ret & 4);

	repeat |= (r.brk & 4) || (r.cont & 4);
	return repeat;
}

int sr_exit_without_super (Sema *s, uint32_t idx)
{
	SuperRange r = sr_stmt(s, idx);
	int exits = (r.ret & 1) || (r.brk & 1);

	return exits || (r.cont & 1);
}

static int stmt_terminates (Sema *s, uint32_t idx)
{
	uint8_t type = s->ast->nodes[idx].type;
	int jump = type == NODE_BREAK || type == NODE_CONTINUE;

	return jump || stmt_guarantees(s, idx, 0);
}

static void warn_no_effect (Sema *s, uint32_t idx, TypeId type)
{
	if (type == TYPE_ERROR || expr_has_effect(s, idx)) return;

	error_report(s->err, ERR_WARNING, node_loc(s->ast->nodes + idx),
			"expression has no effect; its result is discarded");
}

static int reject_nested_decl (Sema *s, ASTNode *n)
{
	const char *what = NULL;

	switch (n->type)
	{
	case NODE_VAR_DEC: case NODE_ARR_DEC: case NODE_FN_DEC:
		if (n->flags & NODE_FLAG_EXPORT)
			what = "'export' is only valid on top-level declarations";
		else if (n->flags & NODE_FLAG_PUB)
			what = "'pub' is only valid on top-level declarations";
		else if (n->type == NODE_FN_DEC)
			what = "functions can only be declared at the top level";
		break;
	case NODE_ENUM_DEC: what = "enums can only be declared at the top level"; break;
	case NODE_TYPE_DEC: case NODE_NEWTYPE_DEC:
		what = "types can only be declared at the top level"; break;
	case NODE_STRUCT_DEC: what = "structs can only be declared at the top level"; break;
	case NODE_CLASS_DEC: what = "classes can only be declared at the top level"; break;
	case NODE_MODULE_DEC: what = "'module' can only be declared at the top level"; break;
	case NODE_DEPENDS_DEC: what = "'depends' can only be declared at the top level"; break;
	case NODE_EXTERN_FN_DEC: case NODE_EXTERN_VAR_DEC:
		what = "extern declarations can only appear at the top level"; break;
	default: return 0;
	}
	if (!what) return 0;
	error_report(s->err, ERR_ERROR, node_loc(n), "%s", what);
	return 1;
}

static int defer_forbidden (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	const char *what = NULL;

	switch (n->type)
	{
	case NODE_RET: what = "'return'"; break;
	case NODE_DEFER: what = "another 'defer'"; break;
	default: break;
	}
	if (what) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"a 'defer' body cannot contain %s", what);
		return 1;
	}
	for (uint32_t k = n->child; k != NO_NODE; k = s->ast->nodes[k].next_bro)
		if (defer_forbidden(s, k)) return 1;
	return 0;
}

static int defer_index_const (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	return n->type == NODE_LIT_i64 || n->type == NODE_LIT_u64
			|| n->type == NODE_LIT_CHAR;
}

static int defer_same_path (Sema *s, uint32_t a, uint32_t b)
{
	ASTNode *na = s->ast->nodes + a;
	ASTNode *nb = s->ast->nodes + b;

	while (na->type == NODE_CAST && na->child != NO_NODE) {
		a = na->child;
		na = s->ast->nodes + a;
	}
	while (nb->type == NODE_CAST && nb->child != NO_NODE) {
		b = nb->child;
		nb = s->ast->nodes + b;
	}
	if (na->type != nb->type) return 0;
	if (na->type == NODE_ID) return na->sym == nb->sym;
	if (na->type == NODE_DOT)
		return na->len == nb->len && !memcmp(na->str, nb->str, na->len)
				&& defer_same_path(s, na->child, nb->child);
	if (na->type == NODE_DEREF)
		return defer_same_path(s, na->child, nb->child);
	if (na->type == NODE_INDEX) {
		uint32_t ia;
		uint32_t ib;

		if (!defer_same_path(s, na->child, nb->child)) return 0;
		ia = s->ast->nodes[na->child].next_bro;
		ib = s->ast->nodes[nb->child].next_bro;
		while (ia != NO_NODE && ib != NO_NODE) {
			if (!defer_index_const(s, ia) || !defer_index_const(s, ib)) return 0;
			if (s->ast->nodes[ia].u64 != s->ast->nodes[ib].u64) return 0;
			ia = s->ast->nodes[ia].next_bro;
			ib = s->ast->nodes[ib].next_bro;
		}
		return ia == NO_NODE && ib == NO_NODE;
	}
	return 0;
}

typedef struct DeferWalk {
	uint32_t xsym;
	uint32_t target;
	uint32_t body;
	int cell;
	int reported;
	int assigned;
} DeferWalk;

static int defer_writes_target (Sema *s, DeferWalk *w, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	if (w->target == NO_NODE) return n->type == NODE_ID && n->sym == w->xsym;
	for (;;) {
		while (n->type == NODE_CAST && n->child != NO_NODE) {
			idx = n->child;
			n = s->ast->nodes + idx;
		}
		if (n->type == NODE_ID && n->sym == w->xsym) return 1;
		if (defer_same_path(s, idx, w->target)) return 1;
		if (n->type != NODE_DOT && n->type != NODE_INDEX) return 0;
		idx = n->child;
		n = s->ast->nodes + idx;
	}
}

static int defer_whole_target (Sema *s, DeferWalk *w)
{
	if (w->target == NO_NODE) return 0;
	uint32_t idx = w->target;
	ASTNode *n = s->ast->nodes + idx;

	while (n->type == NODE_CAST && n->child != NO_NODE) {
		idx = n->child;
		n = s->ast->nodes + idx;
	}
	return n->type == NODE_ID && n->sym == w->xsym;
}

static int defer_declared_in (Sema *s, uint32_t idx, uint32_t sym)
{
	ASTNode *n = s->ast->nodes + idx;

	if ((n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC) && n->sym == sym)
		return 1;
	for (uint32_t k = n->child; k != NO_NODE; k = s->ast->nodes[k].next_bro)
		if (defer_declared_in(s, k, sym)) return 1;
	return 0;
}

static uint32_t defer_find_var_dec (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	if (n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC) return idx;
	for (uint32_t k = n->child; k != NO_NODE; k = s->ast->nodes[k].next_bro) {
		uint32_t found = defer_find_var_dec(s, k);

		if (found != NO_NODE) return found;
	}
	return NO_NODE;
}

static void defer_walk_node (Sema *s, DeferWalk *w, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	Symbol *xs = s->table.symbols + w->xsym;

	if (w->target != NO_NODE && defer_same_path(s, idx, w->target)) return;
	if (n->type == NODE_ID && n->sym != NO_SYMBOL && !w->reported
			&& !defer_declared_in(s, w->body, n->sym)) {
		Symbol *sp = s->table.symbols + n->sym;

		if ((sp->kind == SYMBOL_VAR || sp->kind == SYMBOL_PARAM) && sp->depth > 0
				&& (n->sym != w->xsym || !defer_whole_target(s, w))) {
			w->reported = 1;
			error_report(s->err, ERR_ERROR, node_loc(n), "a 'defer (%.*s)' body cannot use local '%.*s' (copy it to a new variable before the 'defer', or use a global)", (int)xs->len, xs->name, (int)n->len, n->str);
		}
	}
	if (((n->type >= NODE_ASSIGN && n->type <= NODE_RS_ASSIGN)
			|| n->type == NODE_INC || n->type == NODE_DEC)
			&& n->child != NO_NODE && !w->assigned) {
		if (defer_writes_target(s, w, n->child)) {
			w->assigned = 1;
			error_report(s->err, ERR_ERROR, node_loc(n), "a 'defer (%.*s)' body cannot assign to '%.*s'", (int)xs->len, xs->name, (int)xs->len, xs->name);
		}
	}
	for (uint32_t k = n->child; k != NO_NODE; k = s->ast->nodes[k].next_bro)
		defer_walk_node(s, w, k);
}

static uint32_t defer_path_root (Sema *s, uint32_t cur, int *cell)
{
	ASTNode *n = s->ast->nodes + cur;

	while (n->type == NODE_DOT || n->type == NODE_INDEX || n->type == NODE_DEREF) {
		if (n->type == NODE_INDEX) {
			for (uint32_t ix = s->ast->nodes[n->child].next_bro; ix != NO_NODE;
					ix = s->ast->nodes[ix].next_bro)
				if (!defer_index_const(s, ix)) {
					error_report(s->err, ERR_ERROR, node_loc(n),
							"the target of 'defer (x)' with a dynamic index is"
							" not supported; use a constant index");
					return NO_NODE;
				}
		}
		if (n->type == NODE_DOT && (n->flags & NODE_FLAG_BITFIELD)) {
			error_report(s->err, ERR_ERROR, node_loc(n),
					"the target of 'defer (x)' cannot be a bitfield");
			return NO_NODE;
		}
		*cell = 1;
		cur = n->child;
		n = s->ast->nodes + cur;
		while (n->type == NODE_CAST && n->child != NO_NODE) {
			cur = n->child;
			n = s->ast->nodes + cur;
		}
	}
	return cur;
}

static uint32_t defer_target_root (Sema *s, uint32_t target, int *cell, uint32_t *root_node)
{
	ASTNode *n = s->ast->nodes + target;
	Symbol *sp;
	uint32_t cur = target;

	*cell = 0;
	finalize_type(s, target, check_expr(s, target));
	n = s->ast->nodes + target;
	while (n->type == NODE_CAST && n->child != NO_NODE) {
		cur = n->child;
		n = s->ast->nodes + cur;
	}
	*root_node = cur;
	cur = defer_path_root(s, cur, cell);
	if (cur == NO_NODE) return NO_SYMBOL;
	n = s->ast->nodes + cur;
	if (n->type != NODE_ID || n->sym == NO_SYMBOL) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"the target of 'defer (x)' must be a local variable");
		return NO_SYMBOL;
	}
	sp = s->table.symbols + n->sym;
	if ((sp->kind != SYMBOL_VAR && sp->kind != SYMBOL_PARAM) || sp->depth == 0
			|| sp->is_static) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"the target '%.*s' of 'defer (x)' is not a local variable",
				(int)n->len, n->str);
		return NO_SYMBOL;
	}
	return n->sym;
}

void check_defer (Sema *s, uint32_t idx, int top)
{
	ASTNode *n = s->ast->nodes + idx;
	uint32_t body = (uint32_t)n->u64;
	uint32_t xsym = NO_SYMBOL;

	n->data_type = TYPE_VOID;
	if (body == NO_NODE) return;
	uint32_t target = NO_NODE;
	int cell = 0;

	if (n->child != NO_NODE) xsym = defer_target_root(s, n->child, &cell, &target);
	if (top) {
		uint32_t found = defer_find_var_dec(s, body);

		if (found != NO_NODE)
			error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + found),
					"a top-level 'defer' body cannot declare variables");
	}
	defer_forbidden(s, body);
	uint32_t saved_base = s->defer_loop_base;
	int saved_in_defer = s->in_defer;

	s->defer_loop_base = s->loop_depth;
	s->in_defer = 1;
	check_statement(s, body);
	s->defer_loop_base = saved_base;
	s->in_defer = saved_in_defer;
	if (xsym != NO_SYMBOL) {
		DeferWalk w = { xsym, target, body, cell, 0, 0 };

		defer_walk_node(s, &w, body);
	}
}

static void check_statement (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	switch (n->type)
	{
	case NODE_VAR_DEC: case NODE_ARR_DEC:
		reject_nested_decl(s, n);
		check_var_dec(s, idx);
		return;
	case NODE_BLOCK: check_block(s, idx); return;
	case NODE_RET: check_return(s, idx); return;
	case NODE_BREAK: case NODE_CONTINUE: check_loop_jump(s, idx); return;
	case NODE_MULTI_ASSIGN: check_multi_assign(s, idx); return;
	case NODE_WHILE: check_while(s, idx); return;
	case NODE_DO_WHILE: check_do_while(s, idx); return;
	case NODE_FOR: check_for(s, idx); return;
	case NODE_IF: check_if(s, idx); return;
	case NODE_SWITCH: check_switch(s, idx); return;
	case NODE_INC: case NODE_DEC: check_inc_dec(s, idx); return;
	case NODE_DELETE: check_delete(s, idx); return;
	case NODE_DROP: check_drop(s, idx); return;
	case NODE_RESET: check_reset(s, idx); return;
	case NODE_DEFER: check_defer(s, idx, 0); return;
	case NODE_EMPTY: n->data_type = TYPE_VOID; return;
	case NODE_FN_DEC: case NODE_ENUM_DEC:
	case NODE_TYPE_DEC: case NODE_NEWTYPE_DEC:
	case NODE_STRUCT_DEC: case NODE_CLASS_DEC:
	case NODE_MODULE_DEC: case NODE_DEPENDS_DEC:
	case NODE_EXTERN_FN_DEC: case NODE_EXTERN_VAR_DEC:
		reject_nested_decl(s, n);
		return;
	default: {
		TypeId type = check_expr(s, idx);
		finalize_type(s, idx, type);
		warn_no_effect(s, idx, type);
		return;
	}
	}
}
