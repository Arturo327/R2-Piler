#include "sema/common.h"
#include "sema/tmpl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RESERVED_PREFIX "__r2_"
#define RESERVED_PREFIX_LEN (sizeof(RESERVED_PREFIX) - 1)
#define RESERVED_MANGLE_PREFIX "_r2_"
#define RESERVED_MANGLE_LEN (sizeof(RESERVED_MANGLE_PREFIX) - 1)

ErrorLoc node_loc (ASTNode *n)
{
	ErrorLoc loc = {
		.line = n->line,
		.col = n->col,
		.len = n->len ? n->len : 1
	};
	return loc;
}

static void init_growables (Sema *s, Arena *arena)
{
	s->init_order_count = 0;
	s->init_order_cap = 16;
	s->init_order = arena_alloc(arena, sizeof(uint32_t) * s->init_order_cap);
	s->static_count = 0;
	s->static_cap = 16;
	s->statics = arena_alloc(arena, sizeof(uint32_t) * s->static_cap);
	s->dead_count = 0;
	s->dead_cap = 16;
	s->dead = arena_alloc(arena, sizeof(DeadWrite) * s->dead_cap);
	s->place_count = 0;
	s->place_cap = 16;
	s->places = arena_alloc(arena, sizeof(AggPlace) * s->place_cap);
	s->dead_place_count = 0;
	s->dead_place_cap = 16;
	s->dead_places = arena_alloc(arena, sizeof(AggPlace) * s->dead_place_cap);
}

static void init_import_state (Sema *s)
{
	s->mod_name = NULL;
	s->mod_len = 0;
	s->mod_seen = 0;
	s->deps = NULL;
	s->dep_lens = NULL;
	s->dep_count = 0;
	s->dep_cap = 0;
	s->modules = NULL;
	s->module_count = 0;
	s->module_cap = 0;
	memset(&s->module_index, 0, sizeof(s->module_index));
	s->aliases = NULL;
	s->alias_count = 0;
	s->alias_cap = 0;
	memset(&s->alias_index, 0, sizeof(s->alias_index));
	s->bindings = NULL;
	s->binding_count = 0;
	s->binding_cap = 0;
	memset(&s->binding_index, 0, sizeof(s->binding_index));
	s->links = NULL;
	s->link_count = 0;
	s->link_cap = 0;
	s->link_map = NULL;
	s->link_map_size = 0;
	s->flag_stack = NULL;
	s->flag_cap = 0;
	s->flag_top = 0;
	s->pre_args = NULL;
	s->pre_count = 0;
	s->pre_cap = 0;
	s->fn_expected = TYPE_ERROR;
	init_tmpl_state(s);
}

void sema_init (Sema *s, Arena *arena, AST *ast, ErrorReporter *err)
{
	s->ast = ast;
	s->err = err;
	s->arena = arena;
	s->depth = 0;
	s->loop_depth = 0;
	s->defer_loop_base = 0;
	s->in_defer = 0;
	s->init_node = NO_NODE;
	s->curr_ret = TYPE_VOID;
	s->curr_ret_list = NO_NODE;
	init_growables(s, arena);
	s->write_root = NO_NODE;
	s->addr_operand = 0;
	s->curr_fn = NO_SYMBOL;
	s->curr_class = TYPE_ERROR;
	s->expr_depth = 0;
	s->too_deep = 0;
	s->ref_arg = 0;
	s->in_imported = 0;
	s->type_retry = 0;
	s->type_deferred = 0;
	init_import_state(s);
	symtab_init(&s->table, arena);
	error_set_hooks(s->err, tmpl_diag_allow, tmpl_diag_after, s);
}

void sema_add_import_link (Sema *s, uint32_t node, const char *sym)
{
	s->link_map = NULL;
	s->link_map_size = 0;
	if (s->link_count == s->link_cap) {
		uint32_t cap = s->link_cap ? s->link_cap * 2 : 16;

		s->links = arena_realloc(s->arena, s->links,
				sizeof(ImportLink) * s->link_cap, sizeof(ImportLink) * cap);
		s->link_cap = cap;
	}
	s->links[s->link_count].node = node;
	s->links[s->link_count].sym = sym;
	s->link_count++;
}

static void build_import_index (Sema *s)
{
	uint32_t size = 0;

	for (uint32_t i = 0; i < s->link_count; i++)
		if (s->links[i].node + 1 > size) size = s->links[i].node + 1;
	s->link_map_size = size;
	s->link_map = arena_alloc(s->arena, sizeof(uint32_t) * (size ? size : 1));
	memset(s->link_map, 0, sizeof(uint32_t) * size);
	for (uint32_t i = 0; i < s->link_count; i++)
		s->link_map[s->links[i].node] = i + 1;
}

const char *sema_import_link (Sema *s, uint32_t node)
{
	if (!s->link_map) build_import_index(s);
	if (node < s->link_map_size && s->link_map[node])
		return s->links[s->link_map[node] - 1].sym;
	return NULL;
}

ImportFx *sema_find_import_fx (Sema *s, const char *sym, uint16_t len)
{
	for (uint32_t i = 0; i < s->import_fx_count; i++) {
		ImportFx *fx = s->import_fx + i;

		if (fx->sym_len == len && memcmp(fx->sym, sym, len) == 0) return fx;
	}
	return NULL;
}

static const char *reserved_prefix (char *name, uint16_t len)
{
	if (len >= RESERVED_PREFIX_LEN && memcmp(name, RESERVED_PREFIX, RESERVED_PREFIX_LEN) == 0)
		return RESERVED_PREFIX;
	if (len >= RESERVED_MANGLE_LEN && memcmp(name, RESERVED_MANGLE_PREFIX, RESERVED_MANGLE_LEN) == 0)
		return RESERVED_MANGLE_PREFIX;
	return NULL;
}

static void check_reserved_name (Sema *s, char *name, uint16_t len, uint32_t decl_node)
{
	const char *prefix = s->depth == 0
			&& !(s->ast->nodes[decl_node].flags & NODE_FLAG_IMPORTED)
			? reserved_prefix(name, len) : NULL;

	if (!prefix) return;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + decl_node),
			"identifiers starting with '%s' are reserved", prefix);
}

static int declarations_collide (Sema *s, uint32_t decl, uint32_t old_idx)
{
	Symbol *old = s->table.symbols + old_idx;

	if (old->kind != SYMBOL_FN) return 1;
	if (!fn_overloadable(s, decl)) return 1;
	if (old->decl == NO_NODE || !fn_overloadable(s, old->decl)) return 1;
	if (is_tmpl_decl(s, decl) || is_tmpl_decl(s, old->decl)) {
		if (!is_tmpl_decl(s, decl) || !is_tmpl_decl(s, old->decl)) return 0;
		if (tmpl_param_count(s, decl) != tmpl_param_count(s, old->decl)) return 0;
		return tmpl_decls_equal(s, decl, old->decl);
	}
	return fn_signatures_equal(s, decl, old->decl);
}

static int has_decl_conflict (Sema *s, char *name, uint16_t len, uint32_t decl)
{
	uint32_t prev = NO_SYMBOL;

	while ((prev = symtab_find_at(&s->table, name, len, s->depth, prev))
			!= NO_SYMBOL)
		if (declarations_collide(s, decl, prev)) return 1;
	return 0;
}

uint32_t sema_declare_named (Sema *s, uint32_t decl_node, const char *name, uint16_t len, SymKind kind, TypeId type)
{
	ASTNode *decl = s->ast->nodes + decl_node;

	check_reserved_name(s, decl->str, decl->len, decl_node);
	if (has_decl_conflict(s, (char *)name, len, decl_node))
		error_report(s->err, ERR_ERROR, node_loc(decl),
				"'%.*s' already declared in this scope", (int)len, name);

	Symbol sym = {
		.name = (char *)name,
		.len = len,
		.line = decl->line,
		.col = decl->col,
		.decl = decl_node,
		.depth = s->depth,
		.kind = (uint8_t)kind,
		.type = type,
		.view = kind == SYMBOL_VAR && decl->type == NODE_VAR_DEC
				&& type_kind(type) == TK_ARRAY
	};

	int aggregate = decl->data_type != TYPE_ERROR
			&& type_is_aggregate(decl->data_type);
	const char *link = s->depth == 0 ? sema_import_link(s, decl_node) : NULL;

	if (link) sym.link = link;
	if (kind == SYMBOL_PARAM || (kind == SYMBOL_VAR && (decl->child != NO_NODE
			|| decl->type == NODE_EXTERN_VAR_DEC || aggregate
			|| (decl->flags & NODE_FLAG_IMPORTED))))
		sym.assigned = 1;

	uint32_t sym_idx = symtab_declare(&s->table, s->arena, &sym);
	s->ast->nodes[decl_node].sym = sym_idx;
	agg_declare(s, sym_idx, decl_node);
	return sym_idx;
}

uint32_t sema_declare (Sema *s, uint32_t decl_node, SymKind kind, TypeId type)
{
	ASTNode *decl = s->ast->nodes + decl_node;

	return sema_declare_named(s, decl_node, decl->str, decl->len, kind, type);
}

uint32_t sema_rename_symbol (Sema *s, uint32_t sym, const char *name, uint16_t len)
{
	symtab_rename(&s->table, sym, (char *)name, len);
	return sym;
}

uint32_t sema_new_node (Sema *s, const ASTNode *node)
{
	uint32_t idx = s->ast->count++;

	if (idx >= s->ast->cap) {
		uint32_t new_cap = s->ast->cap ? s->ast->cap << 1 : 64;

		if (getenv("R2P_NO_REALLOC"))
			fprintf(stderr, "warning: AST array reallocated during sema at node %u (cap %u)\n",
					idx, s->ast->cap);
		s->ast->nodes = arena_realloc(s->arena, s->ast->nodes,
				(size_t)s->ast->cap * sizeof(ASTNode), (size_t)new_cap * sizeof(ASTNode));
		s->ast->cap = new_cap;
	}
	s->ast->nodes[idx] = *node;
	return idx;
}

int sema_target_is_param (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	while (n->type == NODE_CAST && n->child != NO_NODE)
		n = s->ast->nodes + n->child;
	if (n->type != NODE_ID || n->sym == NO_SYMBOL) return 0;
	return s->table.symbols[n->sym].kind == SYMBOL_PARAM;
}

uint32_t sema_wrap_cast (Sema *s, uint32_t child, TypeId to_type)
{
	ASTNode *c = s->ast->nodes + child;
	ASTNode cast = {0};

	cast.type = NODE_CAST;
	cast.data_type = to_type;
	cast.line = c->line;
	cast.col = c->col;
	cast.len = 2;
	cast.child = child;
	cast.next_bro = c->next_bro;
	cast.sym = NO_NODE;
	cast.type_node = NO_TYPE_NODE;

	c->next_bro = NO_NODE;
	return sema_new_node(s, &cast);
}

uint32_t sema_make_id (Sema *s, ASTNode *src)
{
	ASTNode raw = {0};

	raw.type = NODE_ID;
	raw.str = src->str;
	raw.len = src->len;
	raw.line = src->line;
	raw.col = src->col;
	raw.sym = NO_SYMBOL;
	raw.type_node = NO_TYPE_NODE;
	return sema_new_node(s, &raw);
}

uint32_t sema_ref_value (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	ASTNode raw = {0};

	raw.type = NODE_ID;
	raw.str = n->str;
	raw.len = n->len;
	raw.sym = n->sym;
	raw.data_type = n->data_type;
	raw.line = n->line;
	raw.col = n->col;
	raw.child = NO_NODE;
	raw.next_bro = NO_NODE;

	uint32_t raw_idx = sema_new_node(s, &raw);
	n = s->ast->nodes + idx;
	TypeId ptr = n->data_type;

	n->type = NODE_DEREF;
	n->flags = NODE_FLAG_REF;
	n->child = raw_idx;
	n->sym = NO_SYMBOL;
	n->data_type = types[ptr].base;
	return n->data_type;
}

uint32_t sema_wrap_deref (Sema *s, uint32_t child, TypeId to_type)
{
	ASTNode *c = s->ast->nodes + child;
	ASTNode deref = {0};

	deref.type = NODE_DEREF;
	deref.data_type = to_type;
	deref.line = c->line;
	deref.col = c->col;
	deref.len = 1;
	deref.child = child;
	deref.next_bro = c->next_bro;
	deref.sym = NO_NODE;
	deref.type_node = NO_TYPE_NODE;

	c->next_bro = NO_NODE;
	return sema_new_node(s, &deref);
}

uint32_t sema_wrap_addr (Sema *s, uint32_t child)
{
	ASTNode *c = s->ast->nodes + child;
	ASTNode addr = {0};

	addr.type = NODE_ADDR;
	addr.line = c->line;
	addr.col = c->col;
	addr.len = 1;
	addr.child = child;
	addr.next_bro = c->next_bro;
	addr.sym = NO_NODE;
	addr.type_node = NO_TYPE_NODE;

	c->next_bro = NO_NODE;
	return sema_new_node(s, &addr);
}

void reserve_cast_nodes (Sema *s)
{
	uint32_t old_cap = s->ast->cap;
	uint32_t max_t = tmpl_max_subtree(s);
	uint64_t want = (uint64_t)s->ast->count * 8 + 64
			+ (uint64_t)max_t * 258;
	uint32_t new_cap = want > UINT32_MAX ? UINT32_MAX : (uint32_t)want;

	if (new_cap <= old_cap) return;

	s->ast->nodes = arena_realloc(s->arena, s->ast->nodes,
			(size_t)old_cap * sizeof(ASTNode), (size_t)new_cap * sizeof(ASTNode));
	s->ast->cap = new_cap;
}

void check_const_init (Sema *s, ASTNode *n)
{
	if (!type_is_const(n->data_type) || n->child != NO_NODE) return;
	if (n->type == NODE_EXTERN_VAR_DEC || (n->flags & NODE_FLAG_IMPORTED)) return;
	error_report(s->err, ERR_ERROR, node_loc(n),
			"const %s '%.*s' requires an initializer",
			n->type == NODE_ARR_DEC ? "array" : "variable",
			(int)n->len, n->str);
}

void check_storage_decl (Sema *s, ASTNode *n)
{
	if (n->data_type == TYPE_ERROR) return;

	TypeKind kind = type_kind(n->data_type);
	int is_arr = n->type == NODE_ARR_DEC;
	int is_view = n->type == NODE_VAR_DEC && kind == TK_ARRAY;

	if (is_arr && kind != TK_ARRAY) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"'arr' declarations must have an array type");
		n->data_type = TYPE_ERROR;
		return;
	}
	if (is_view && s->depth == 0) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"a view variable can only be declared inside a function;"
				" use 'arr' for a global array");
		n->data_type = TYPE_ERROR;
		return;
	}
	if (is_view && (n->flags & NODE_FLAG_STATIC)) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"a 'static' view is not supported; use 'static arr'");
		n->data_type = TYPE_ERROR;
	}
}

uint8_t *sema_flags_push (Sema *s, uint32_t n)
{
	uint32_t want = n ? n : 1;

	if (s->flag_top + want > s->flag_cap) {
		uint32_t new_cap = s->flag_cap ? s->flag_cap << 1 : 1024;

		while (new_cap < s->flag_top + want) new_cap <<= 1;
		s->flag_stack = arena_realloc(s->arena, s->flag_stack,
				s->flag_cap, new_cap);
		s->flag_cap = new_cap;
	}
	uint8_t *p = s->flag_stack + s->flag_top;

	s->flag_top += n;
	return p;
}

void sema_flags_pop (Sema *s, uint32_t n)
{
	s->flag_top -= n;
}
