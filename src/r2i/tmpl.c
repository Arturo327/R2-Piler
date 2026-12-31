#include "r2i/internal.h"
#include "ir/internal.h"
#include "sema/common.h"
#include "sema/tmpl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct R2iTmpl {
	R2i *r;
	Sema *s;
	AST *ast;
	uint8_t *emitted;
} R2iTmpl;

static int tmpl_node_has_str (uint8_t type, uint16_t flags)
{
	if (type == NODE_FN_CALL && (flags & NODE_FLAG_INDIRECT)) return 0;
	switch (type)
	{
	case NODE_ID: case NODE_FN_CALL: case NODE_VAR_DEC: case NODE_ARR_DEC:
	case NODE_EXTERN_VAR_DEC: case NODE_FN_DEC: case NODE_EXTERN_FN_DEC:
	case NODE_STRUCT_DEC: case NODE_CLASS_DEC: case NODE_FIELD_DEC:
	case NODE_ENUM_DEC: case NODE_ENUM_VAL: case NODE_TYPE_DEC:
	case NODE_NEWTYPE_DEC: case NODE_TYPE_REF: case NODE_DOT:
	case NODE_FIELD_INIT: case NODE_NAMED_ARG: case NODE_LIT_STR:
	case NODE_TMPL_PARAM: case NODE_MODULE_DEC: case NODE_IMPORT_DEC:
	case NODE_FROM_DEC: case NODE_DEPENDS_DEC: case NODE_ALLOCATOR_DEC:
	case NODE_DEALLOCATOR_DEC:
		return 1;
	default:
		return 0;
	}
}

static int tmpl_u64_is_ref (ASTNode *n)
{
	switch (n->type)
	{
	case NODE_INDEX_INIT: case NODE_DEFER: case NODE_RESET:
		return 1;
	case NODE_NEW_CTOR:
		return (n->flags & NODE_FLAG_CUSTOM_ALLOC) != 0;
	case NODE_FN_CALL:
		return (n->flags & NODE_FLAG_INDIRECT) != 0;
	default:
		return 0;
	}
}

static inline void print_hex (R2i *r, const char *data, uint16_t len)
{
	for (uint16_t i = 0; i < len; i++)
		r2i_printf(r, "%02x", (unsigned char)data[i]);
}

static inline void gather_push (uint32_t *list, uint32_t *count, uint32_t idx)
{
	if (idx == NO_NODE) return;
	list[(*count)++] = idx;
}

static void gather_children (Sema *s, uint32_t old, int is_root, uint32_t *list, uint32_t *count)
{
	ASTNode *n = s->ast->nodes + old;

	gather_push(list, count, n->child);
	if (!is_root) gather_push(list, count, n->next_bro);
	if (n->tmpl != NO_TMPL) gather_push(list, count, n->tmpl);
	if (n->type_node != NO_TYPE_NODE
			&& (uint64_t)old + n->type_node < s->ast->count)
		gather_push(list, count, old + n->type_node);
	if (tmpl_u64_is_ref(n) && (uint32_t)n->u64 != NO_NODE)
		gather_push(list, count, (uint32_t)n->u64);
}

static int gather_sort_cmp (const void *a, const void *b)
{
	uint32_t x = *(const uint32_t *)a;
	uint32_t y = *(const uint32_t *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static uint32_t gather_walk (Sema *s, uint32_t root, uint32_t total, uint32_t *list, uint8_t *seen, uint32_t *work)
{
	uint32_t *next_work = arena_alloc(s->arena, sizeof(uint32_t) * total);
	uint32_t wc = 0;
	uint32_t nc = 0;
	uint32_t lc = 0;

	seen[root] = 1;
	gather_push(work, &wc, root);
	while (wc) {
		uint32_t at = work[--wc];
		uint32_t base_n = nc;

		list[lc++] = at;
		gather_children(s, at, at == root, next_work, &nc);
		for (uint32_t k = base_n; k < nc; k++) {
			uint32_t v = next_work[k];
			if (v >= total || seen[v]) continue;
			seen[v] = 1;
			work[wc++] = v;
		}
	}
	return lc;
}

static uint32_t gather_ast (R2i *r, uint32_t root, uint32_t **out_list, uint32_t *out_count, uint32_t **out_map)
{
	Sema *s = r->sema;
	uint32_t total = s->ast->count;
	uint32_t cap = total ? total : 1;
	uint8_t *seen = arena_alloc(r->ir->arena, total ? total : 1);
	uint32_t *work = arena_alloc(r->ir->arena, sizeof(uint32_t) * cap);
	uint32_t *list = arena_alloc(r->ir->arena, sizeof(uint32_t) * cap);
	uint32_t *map = arena_alloc(r->ir->arena, sizeof(uint32_t) * cap);
	uint32_t lc = 0;

	memset(seen, 0, total ? total : 1);
	memset(map, 0xFF, sizeof(uint32_t) * cap);
	if (root < total) lc = gather_walk(s, root, total, list, seen, work);
	qsort(list, lc, sizeof(uint32_t), gather_sort_cmp);
	for (uint32_t i = 0; i < lc; i++) map[list[i]] = i;
	*out_list = list;
	*out_count = lc;
	*out_map = map;
	return lc;
}

static inline uint32_t local_ref (uint32_t *map, uint32_t total, uint32_t old)
{
	if (old == NO_NODE || old >= total) return NO_NODE;
	return map[old];
}

static void source_line_text (Sema *s, uint32_t line, const char **out, size_t *len)
{
	const char *src = s->err->src;

	*out = "";
	*len = 0;
	if (!src || !line) return;
	uint32_t cur = 1;
	const char *p = src;
	while (cur < line && *p) {
		if (*p++ == '\n') cur++;
	}
	if (cur != line) return;
	const char *start = p;
	while (*p && *p != '\n') p++;
	size_t n = (size_t)(p - start);
	if (n && start[n - 1] == '\r') n--;
	*out = start;
	*len = n;
}

static void emit_lines (R2i *r, uint32_t *list, uint32_t count)
{
	Sema *s = r->sema;
	uint32_t *lines = arena_alloc(r->ir->arena, sizeof(uint32_t) * (count ? count : 1));
	uint32_t lc = 0;

	for (uint32_t i = 0; i < count; i++) {
		uint32_t ln = s->ast->nodes[list[i]].line;

		if (!ln) continue;
		int dup = 0;
		for (uint32_t j = 0; j < lc; j++) if (lines[j] == ln) dup = 1;
		if (!dup) lines[lc++] = ln;
	}
	qsort(lines, lc, sizeof(uint32_t), gather_sort_cmp);
	for (uint32_t i = 0; i < lc; i++) {
		const char *text;
		size_t len;

		source_line_text(s, lines[i], &text, &len);
		r2i_printf(r, "// r2i-tpl: line %u ", lines[i]);
		print_hex(r, text, (uint16_t)len);
		r2i_printf(r, "\n");
	}
}

static int str_has_qualified (const ASTNode *n)
{
	for (uint16_t i = 0; i + 1 < n->len; i++)
		if (n->str && n->str[i] == ':' && n->str[i + 1] == ':') return 1;
	return 0;
}

static int name_in_list (const char **names, uint16_t *lens, uint32_t count, const char *str, uint16_t len)
{
	for (uint32_t i = 0; i < count; i++)
		if (lens[i] == len && memcmp(names[i], str, len) == 0) return 1;
	return 0;
}

typedef struct RefSet {
	const char **names;
	uint16_t *lens;
	uint32_t count;
	uint32_t cap;
	Arena *arena;
} RefSet;

static void ref_add (RefSet *rs, const char *str, uint16_t len)
{
	if (!str || !len) return;
	if (name_in_list(rs->names, rs->lens, rs->count, str, len)) return;
	if (rs->count >= rs->cap) {
		uint32_t era = rs->cap;
		uint32_t cap = rs->cap ? rs->cap << 1 : 16;

		rs->names = arena_realloc(rs->arena, rs->names, sizeof(char *) * era, sizeof(char *) * cap);
		rs->lens = arena_realloc(rs->arena, rs->lens, sizeof(uint16_t) * era, sizeof(uint16_t) * cap);
		rs->cap = cap;
	}
	char *copy = arena_alloc(rs->arena, len + 1);

	memcpy(copy, str, len);
	copy[len] = '\0';
	rs->names[rs->count] = copy;
	rs->lens[rs->count] = len;
	rs->count++;
}

static void collect_ast_names (R2i *r, uint32_t root, RefSet *rs)
{
	uint32_t *list;
	uint32_t count;
	uint32_t *map;

	gather_ast(r, root, &list, &count, &map);
	for (uint32_t i = 0; i < count; i++) {
		ASTNode *n = r->sema->ast->nodes + list[i];

		if (n->type == NODE_ID || n->type == NODE_TYPE_REF
				|| n->type == NODE_FN_CALL) {
			if (!tmpl_node_has_str(n->type, n->flags)) continue;
			if (n->type == NODE_FN_CALL && str_has_qualified(n)) continue;
			ref_add(rs, n->str, n->len);
		}
	}
}

static void collect_type_id_names (R2i *r, TypeId t, RefSet *rs, int depth)
{
	Sema *s = r->sema;

	if (t == TYPE_ERROR || t == TYPE_VOID || depth > 16) return;
	t = type_unconst_of(t);
	if (t < TYPE_COUNT) return;
	TypeKind k = type_kind(t);
	if (k == TK_PTR || k == TK_ARRAY || k == TK_SLICE) {
		collect_type_id_names(r, types[t].base, rs, depth + 1);
		return;
	}
	if (k == TK_FN) {
		for (uint16_t i = 0; i < types[t].param_count; i++)
			collect_type_id_names(r, types[t].params[i], rs, depth + 1);
		for (uint16_t i = 0; i < types[t].ret_count; i++)
			collect_type_id_names(r, types[t].rets[i], rs, depth + 1);
		return;
	}
	uint32_t decl = types[t].decl;

	if (decl != NO_NODE) {
		for (uint32_t i = 0; i < s->table.count; i++) {
			Symbol *sy = s->table.symbols + i;

			if (sy->decl != decl || sy->depth != 0) continue;
			if (sy->kind != SYMBOL_TYPE && sy->kind != SYMBOL_ENUM) continue;
			ref_add(rs, sy->name, sy->len);
			break;
		}
	}
	if (k == TK_ALIAS || k == TK_NEWTYPE)
		collect_type_id_names(r, types[t].base, rs, depth + 1);
}

static void collect_type_node_names (R2i *r, uint32_t owner, uint16_t tn, RefSet *rs)
{
	ASTNode *n = r->sema->ast->nodes + owner;

	if (tn != NO_TYPE_NODE) {
		uint32_t at = owner + tn;

		if (at < r->sema->ast->count) collect_ast_names(r, at, rs);
	}
	if (n->type == NODE_FIELD_DEC || n->type == NODE_VAR_DEC
			|| n->type == NODE_ARR_DEC || n->type == NODE_TYPE_DEC
			|| n->type == NODE_NEWTYPE_DEC || n->type == NODE_ENUM_DEC)
		collect_type_id_names(r, n->data_type, rs, 0);
}

static inline void collect_default_expr (R2i *r, uint32_t child, RefSet *rs)
{
	if (child != NO_NODE) collect_ast_names(r, child, rs);
}

static void collect_fn_sig_names (R2i *r, uint32_t fn_idx, RefSet *rs)
{
	ASTNode *fn = r->sema->ast->nodes + fn_idx;
	uint32_t args = fn->child;
	uint32_t ret = r->sema->ast->nodes[args].next_bro;
	uint32_t p = r->sema->ast->nodes[args].child;

	while (p != NO_NODE) {
		ASTNode *pn = r->sema->ast->nodes + p;
		collect_type_node_names(r, p, pn->type_node, rs);
		collect_type_id_names(r, pn->data_type, rs, 0);
		collect_default_expr(r, pn->child, rs);
		p = pn->next_bro;
	}
	collect_type_node_names(r, ret, r->sema->ast->nodes[ret].type_node, rs);
	collect_type_id_names(r, r->sema->ast->nodes[ret].data_type, rs, 0);
	for (uint32_t item = r->sema->ast->nodes[ret].child; item != NO_NODE;
			item = r->sema->ast->nodes[item].next_bro) {
		ASTNode *in = r->sema->ast->nodes + item;
		collect_type_node_names(r, item, in->type_node, rs);
		collect_type_id_names(r, in->data_type, rs, 0);
	}
}

static void collect_decl_sig_names (R2i *r, uint32_t node_idx, RefSet *rs);

static void collect_member_sig_names (R2i *r, uint32_t c, ASTNode *m, RefSet *rs)
{
	if (m->type == NODE_FIELD_DEC) collect_type_node_names(r, c, m->type_node, rs);
	else if (m->type == NODE_FN_DEC && m->tmpl == NO_TMPL) collect_fn_sig_names(r, c, rs);
	else if (m->type == NODE_STRUCT_DEC) collect_decl_sig_names(r, c, rs);
	else if (m->type == NODE_FN_DEC) collect_fn_sig_names(r, c, rs);
}

static void collect_class_sig_names (R2i *r, uint32_t node_idx, ASTNode *n, RefSet *rs)
{
	Sema *s = r->sema;

	if (n->type_node != NO_TYPE_NODE) collect_type_node_names(r, node_idx, n->type_node, rs);
	if (n->type == NODE_CLASS_DEC) {
		Symbol *cs = n->sym == NO_SYMBOL ? NULL : s->table.symbols + n->sym;
		if (cs && cs->type != TYPE_ERROR) collect_type_id_names(r, types[cs->type].parent, rs, 0);
	}
	for (uint32_t c = n->child; c != NO_NODE; c = s->ast->nodes[c].next_bro)
		collect_member_sig_names(r, c, s->ast->nodes + c, rs);
}

static void collect_decl_sig_names (R2i *r, uint32_t node_idx, RefSet *rs)
{
	ASTNode *n = r->sema->ast->nodes + node_idx;

	switch (n->type) {
	case NODE_FN_DEC: case NODE_EXTERN_FN_DEC:
		collect_fn_sig_names(r, node_idx, rs);
		return;
	case NODE_VAR_DEC: case NODE_ARR_DEC: case NODE_EXTERN_VAR_DEC:
	case NODE_FIELD_DEC: case NODE_TYPE_DEC: case NODE_NEWTYPE_DEC:
		collect_type_node_names(r, node_idx, n->type_node, rs);
		return;
	case NODE_STRUCT_DEC: case NODE_CLASS_DEC:
		collect_class_sig_names(r, node_idx, n, rs);
		return;
	default:
		return;
	}
}

static void emit_tpl_header (R2i *r, uint32_t decl, uint32_t count, int hidden, uint32_t *map)
{
	Sema *s = r->sema;
	ASTNode *fn = s->ast->nodes + decl;
	TmplInfo *info = tmpl_find_info(s, decl);
	const char *mod = info ? info->origin_mod : tmpl_current_mod(s);
	const char *hash = info ? info->hash : tmpl_local_hash(s, decl);
	uint32_t owner = 0;
	int is_method = (fn->flags & NODE_FLAG_METHOD) != 0;
	const char *owner_name = "";
	uint16_t owner_name_len = 0;

	if (is_method) {
		uint32_t tsym = fn->sym;
		if (tsym != NO_SYMBOL && tsym < s->table.count) owner = s->table.symbols[tsym].owner;
		if (owner && owner < type_count) {
			owner_name = types[owner].name;
			owner_name_len = types[owner].len;
		}
	}
	r2i_printf(r, "// r2i-tpl: begin\n");
	r2i_printf(r, "// r2i-tpl: id %s %s\n", mod, hash);
	r2i_printf(r, "// r2i-tpl: decl %u %u %s ", map[decl], count, hidden ? "1" : "0");
	if (is_method) print_hex(r, owner_name, owner_name_len);
	else r2i_printf(r, "-");
	r2i_printf(r, "\n");
	r2i_printf(r, "// r2i-tpl: file ");
	print_hex(r, r->source_rel ? r->source_rel : "", (uint16_t)(r->source_rel ? strlen(r->source_rel) : 0));
	r2i_printf(r, "\n");
}

static void emit_tpl_node (R2i *r, uint32_t i, uint32_t old, uint32_t decl, uint32_t *map, uint32_t total)
{
	Sema *s = r->sema;
	ASTNode *n = s->ast->nodes + old;
	uint32_t tr = NO_NODE;

	if (n->type_node != NO_TYPE_NODE) tr = local_ref(map, total, old + n->type_node);
	r2i_printf(r, "// r2i-tpl: node %u %u %u %u %u %u %u %u %u %u ", i, (unsigned)n->type, (unsigned)n->op, (unsigned)n->fx, (unsigned)n->virt, (unsigned)n->flags, (unsigned)n->line, (unsigned)n->col, (unsigned)n->len, (unsigned)n->vslot);
	r2i_printf(r, "%u %u ", (unsigned)tr, (unsigned)n->data_type);
	uint32_t ch = local_ref(map, total, n->child);
	uint32_t nx = old == decl ? NO_NODE : local_ref(map, total, n->next_bro);
	uint32_t tm = n->tmpl == NO_TMPL ? NO_NODE : local_ref(map, total, n->tmpl);
	uint32_t sy = old == decl ? NO_NODE : n->sym;
	uint64_t u64 = tmpl_u64_is_ref(n) ? (uint64_t)local_ref(map, total, (uint32_t)n->u64) : n->u64;

	if (tmpl_node_has_str(n->type, n->flags)) u64 = 0;
	r2i_printf(r, "%u %u %u %u ", (unsigned)ch, (unsigned)nx, (unsigned)sy, (unsigned)tm);
	r2i_printf(r, "%llu ", (unsigned long long)u64);
	if (tmpl_node_has_str(n->type, n->flags) && n->str) print_hex(r, n->str, n->len);
	r2i_printf(r, "\n");
}

static const char *fx_link_sym (R2i *r, TypeFx *fx, uint16_t *out_len)
{
	if (!fx->fn || !fx->fn_len) return NULL;
	AST *ast = r->sema->ast;
	uint32_t found = NO_NODE;
	int count = 0;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type != NODE_FN_DEC && n->type != NODE_EXTERN_FN_DEC) continue;
		if (!n->str || n->len != fx->fn_len
				|| memcmp(n->str, fx->fn, fx->fn_len) != 0) continue;
		if (n->flags & NODE_FLAG_IMPORTED) continue;
		found = idx;
		count++;
	}
	if (count != 1 || found == NO_NODE) return NULL;
	uint32_t sym = ast->nodes[found].sym;

	if (sym == NO_SYMBOL) return NULL;
	uint32_t id = r->sema->table.symbols[sym].ir_id;

	if (id == NO_REG || id >= r->ir->fn_count || !r->ir->fns[id].sym)
		return NULL;
	*out_len = (uint16_t)strlen(r->ir->fns[id].sym);
	return r->ir->fns[id].sym;
}

static void emit_template_record (R2i *r, uint32_t decl, int hidden, RefSet *rs, int collect_refs)
{
	Sema *s = r->sema;
	uint32_t *list;
	uint32_t count;
	uint32_t *map;
	uint32_t total = s->ast->count;

	gather_ast(r, decl, &list, &count, &map);
	emit_tpl_header(r, decl, count, hidden, map);
	emit_lines(r, list, count);
	for (uint32_t i = 0; i < count; i++) emit_tpl_node(r, i, list[i], decl, map, total);
	for (uint32_t i = 0; i < s->type_fx_count; i++) {
		TypeFx *fx = s->type_fx + i;

		if (fx->node >= total || map[fx->node] == NO_NODE) continue;
		r2i_printf(r, "// r2i-tpl: fx %u %u %u ", map[fx->node], (unsigned)fx->level, (unsigned)fx->mark);
		uint16_t flen = 0;
		const char *link = fx_link_sym(r, fx, &flen);

		if (link) print_hex(r, link, flen);
		else if (fx->fn && fx->fn_len) print_hex(r, fx->fn, fx->fn_len);
		else r2i_printf(r, "-");
		r2i_printf(r, "\n");
	}
	r2i_printf(r, "// r2i-tpl: end\n");
	if (collect_refs) collect_ast_names(r, decl, rs);
}

static void emit_hidden_meta (R2i *r, uint32_t node_idx)
{
	Sema *s = r->sema;
	ASTNode *n = s->ast->nodes + node_idx;
	Symbol *sym = n->sym == NO_SYMBOL ? NULL : s->table.symbols + n->sym;
	const char *target = NULL;
	uint16_t tlen = 0;

	if (n->type == NODE_FN_DEC && sym && sym->ir_id < r->ir->fn_count) {
		target = r->ir->fns[sym->ir_id].sym;
		tlen = (uint16_t)strlen(target);
	} else if ((n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC)
			&& sym && sym->ir_id < r->ir->global_count) {
		target = r->ir->globals[sym->ir_id].sym;
		tlen = (uint16_t)strlen(target);
	} else if (sym && sym->type && sym->type < r->type_total
			&& r->type_syms[sym->type]) {
		target = r->type_syms[sym->type];
		tlen = (uint16_t)strlen(target);
	}
	if (!target) return;
	r2i_printf(r, "// r2i-hidden: ");
	print_hex(r, n->str, n->len);
	r2i_printf(r, " ");
	print_hex(r, target, tlen);
	r2i_printf(r, "\n");
}

static const char *decl_target_name (R2i *r, ASTNode *n)
{
	Symbol *sym = n->sym == NO_SYMBOL ? NULL : r->sema->table.symbols + n->sym;

	if (!sym) return NULL;
	if (n->type == NODE_FN_DEC && sym->ir_id < r->ir->fn_count)
		return r->ir->fns[sym->ir_id].sym;
	if ((n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC)
			&& sym->ir_id < r->ir->global_count)
		return r->ir->globals[sym->ir_id].sym;
	if (sym->type && sym->type < r->type_total)
		return r->type_syms[sym->type];
	return NULL;
}

static int decl_supported (uint8_t type)
{
	switch (type)
	{
	case NODE_FN_DEC: case NODE_VAR_DEC: case NODE_ARR_DEC:
	case NODE_STRUCT_DEC: case NODE_CLASS_DEC: case NODE_ENUM_DEC:
	case NODE_TYPE_DEC: case NODE_NEWTYPE_DEC:
		return 1;
	default:
		return 0;
	}
}

static void emit_hidden_decl (R2i *r, uint32_t node_idx, uint8_t *emitted)
{
	Sema *s = r->sema;
	ASTNode *n = s->ast->nodes + node_idx;
	Symbol *sym = n->sym == NO_SYMBOL ? NULL : s->table.symbols + n->sym;

	if (emitted[node_idx]) return;
	emitted[node_idx] = 1;
	if (sym && sym->ir_id != NO_REG) {
		if (n->type == NODE_FN_DEC && sym->ir_id < r->ir->fn_count)
			r->ir->fns[sym->ir_id].is_pub = 1;
		else if ((n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC)
				&& sym->ir_id < r->ir->global_count)
			r->ir->globals[sym->ir_id].is_pub = 1;
	}
	r2i_make_decl(r, n);
	r2i_printf(r, "\n");
	emit_hidden_meta(r, node_idx);
}

static void emit_hidden_class_templates (R2iTmpl *rt, uint32_t cls, RefSet *rs)
{
	Sema *s = rt->s;

	for (uint32_t m = s->ast->nodes[cls].child; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *mf = s->ast->nodes + m;

		if (mf->type != NODE_FN_DEC || mf->tmpl == NO_TMPL || rt->emitted[m]) continue;
		rt->emitted[m] = 1;
		emit_template_record(rt->r, m, 1, rs, 1);
		collect_decl_sig_names(rt->r, m, rs);
	}
}

static void process_hidden_ref (R2iTmpl *rt, uint32_t decl, ASTNode *dn, RefSet *rs)
{
	if (dn->tmpl != NO_TMPL) {
		rt->emitted[decl] = 1;
		emit_template_record(rt->r, decl, 1, rs, 1);
		collect_decl_sig_names(rt->r, decl, rs);
		return;
	}
	if (!decl_supported(dn->type) || !decl_target_name(rt->r, dn)) return;
	emit_hidden_decl(rt->r, decl, rt->emitted);
	collect_decl_sig_names(rt->r, decl, rs);
	if (dn->type == NODE_CLASS_DEC) emit_hidden_class_templates(rt, decl, rs);
}

static void process_refs (R2iTmpl *rt, RefSet *rs)
{
	Sema *s = rt->s;
	uint32_t i = 0;

	while (i < rs->count) {
		const char *name = rs->names[i];
		uint16_t len = rs->lens[i];
		i++;
		for (uint32_t sym_idx = 0; sym_idx < s->table.count; sym_idx++) {
			Symbol *sym = s->table.symbols + sym_idx;
			if (sym->depth != 0 || sym->decl == NO_NODE) continue;
			if (sym->len != len || memcmp(sym->name, name, len)) continue;
			ASTNode *dn = s->ast->nodes + sym->decl;
			if (dn->flags & (NODE_FLAG_IMPORTED | NODE_FLAG_C_IMPORT | NODE_FLAG_EXPORT | NODE_FLAG_PUB)) continue;
			if (rt->emitted[sym->decl]) continue;
			process_hidden_ref(rt, sym->decl, dn, rs);
		}
	}
}

int r2i_has_templates_class (Sema *s, uint32_t cls)
{
	for (uint32_t m = s->ast->nodes[cls].child; m != NO_NODE;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;
		if (fn->type == NODE_FN_DEC && fn->tmpl != NO_TMPL) return 1;
	}
	return 0;
}

typedef struct TemplateList {
	uint32_t *decls;
	uint32_t count;
	uint32_t cap;
} TemplateList;

static void tmpl_list_add (TemplateList *tl, Arena *a, uint32_t decl)
{
	if (tl->count >= tl->cap) {
		uint32_t old = tl->cap;
		uint32_t cap = old ? old << 1 : 8;

		tl->decls = arena_realloc(a, tl->decls, sizeof(uint32_t) * old, sizeof(uint32_t) * cap);
		tl->cap = cap;
	}
	tl->decls[tl->count++] = decl;
}

static void collect_pub_templates (R2iTmpl *rt, TemplateList *tl)
{
	AST *ast = rt->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->flags & NODE_FLAG_IMPORTED) continue;
		if (n->type == NODE_FN_DEC && n->tmpl != NO_TMPL
				&& (n->flags & NODE_FLAG_PUB))
			tmpl_list_add(tl, rt->r->ir->arena, idx);
		if (n->type == NODE_CLASS_DEC && (n->flags & NODE_FLAG_PUB)) {
			for (uint32_t m = n->child; m != NO_NODE;
					m = ast->nodes[m].next_bro) {
				ASTNode *fn = ast->nodes + m;
				if (fn->type == NODE_FN_DEC && fn->tmpl != NO_TMPL
						&& !(fn->flags & NODE_FLAG_PRIV))
					tmpl_list_add(tl, rt->r->ir->arena, m);
			}
		}
	}
}

static IRFn *instance_irfn (R2i *r, TmplInstance *it)
{
	if (it->sym != NO_SYMBOL && it->sym < r->sema->table.count) {
		uint32_t id = r->sema->table.symbols[it->sym].ir_id;

		if (id != NO_REG && id < r->ir->fn_count) return r->ir->fns + id;
	}
	for (uint32_t i = 0; i < r->ir->fn_count; i++)
		if (r->ir->fns[i].sym && strcmp(r->ir->fns[i].sym, it->link) == 0)
			return r->ir->fns + i;
	return NULL;
}

static void emit_param_rel_line (R2i *r, IRFn *fn)
{
	int any = 0;

	for (uint32_t i = 0; i < fn->param_count; i++) {
		int rel = fn->param_releases && fn->param_releases[i];
		int own = fn->param_annot && (fn->param_annot[i] & IR_PARAM_OWN_FN);

		if (rel || own) any = 1;
	}
	if (!any) return;
	r2i_printf(r, "// param-rel: %s", fn->sym);
	for (uint32_t i = 0; i < fn->param_count; i++) {
		int rel = fn->param_releases && fn->param_releases[i];
		int own = fn->param_annot && (fn->param_annot[i] & IR_PARAM_OWN_FN);

		if (!rel && !own) continue;
		r2i_printf(r, " %u=%d:%s", i, own ? 1 : 0, rel ? fn->param_releases[i] : "-");
	}
	r2i_printf(r, "\n");
}

static void emit_instance_meta (R2i *r, IRFn *fn)
{
	if (!fn || !fn->sym) return;
	ASTNode *n = fn->decl < r->ir->ast->count
			? r->ir->ast->nodes + fn->decl : NULL;
	int vararg = 0;

	if (n && n->type == NODE_FN_DEC) {
		uint32_t args = r->ir->ast->nodes[n->child].flags;

		vararg = (args & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) != 0;
	}
	if (fn->has_effects || fn->has_vararg_effect || vararg)
		emit_fx(r, fn, vararg);
	emit_param_rel_line(r, fn);
	if (fn->has_effects && fn->ret_effect != IR_RET_NONE && fn->ret_count <= 1) {
		const char *name = "none";
		const char *rel = fn->ret_release ? fn->ret_release : "-";

		if (fn->ret_effect == IR_RET_RELEASE) name = "release";
		else if (fn->ret_effect == IR_RET_DELETE) name = "delete";
		else if (fn->ret_effect == IR_RET_DROP) name = "drop";
		r2i_printf(r, "// ret-effect: %s %s %s\n", fn->sym, name, rel);
	}
	r2i_make_ret_alias(r, fn);
	r2i_make_ret_destroy(r, fn);
}

static void emit_class_priv_templates (R2iTmpl *rt, ASTNode *n, RefSet *rs)
{
	for (uint32_t m = n->child; m != NO_NODE; m = rt->ast->nodes[m].next_bro) {
		ASTNode *fn = rt->ast->nodes + m;

		if (fn->type != NODE_FN_DEC || fn->tmpl == NO_TMPL
				|| !(fn->flags & NODE_FLAG_PRIV) || rt->emitted[m]) continue;
		rt->emitted[m] = 1;
		emit_template_record(rt->r, m, 1, rs, 1);
		collect_decl_sig_names(rt->r, m, rs);
	}
}

static void emit_pub_class_priv_templates (R2iTmpl *rt, RefSet *rs)
{
	AST *ast = rt->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE; idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type != NODE_CLASS_DEC || !(n->flags & NODE_FLAG_PUB)
				|| (n->flags & NODE_FLAG_IMPORTED)) continue;
		emit_class_priv_templates(rt, n, rs);
	}
}

static void emit_instances (R2i *r)
{
	Sema *s = r->sema;

	for (uint32_t i = 0; i < s->instance_count; i++) {
		TmplInstance *it = s->instances + i;

		if (!it->generated || !it->is_public) continue;
		r2i_printf(r, "// r2i-inst: %s %s %s ", it->origin_mod, it->hash, it->link);
		print_hex(r, it->arg_key, (uint16_t)strlen(it->arg_key));
		r2i_printf(r, "\n");
		emit_instance_meta(r, instance_irfn(r, it));
	}
}

void r2i_make_templates (R2i *r)
{
	R2iTmpl rt = { r, r->sema, r->ir->ast, NULL };
	TemplateList tl = {0};
	RefSet refs = { NULL, NULL, 0, 0, r->ir->arena };

	rt.emitted = arena_alloc(r->ir->arena, rt.ast->count ? rt.ast->count : 1);
	memset(rt.emitted, 0, rt.ast->count ? rt.ast->count : 1);
	collect_pub_templates(&rt, &tl);
	for (uint32_t i = 0; i < tl.count; i++) {
		uint32_t d = tl.decls[i];
		if (rt.emitted[d]) continue;
		rt.emitted[d] = 1;
		emit_template_record(r, d, 0, &refs, 1);
		collect_decl_sig_names(r, d, &refs);
	}
	emit_pub_class_priv_templates(&rt, &refs);
	process_refs(&rt, &refs);
	emit_instances(r);
}

static void mark_alias_import (R2i *r, const char *str, uint16_t len)
{
	Sema *s = r->sema;

	for (uint16_t i = 0; i + 1 < len; i++) {
		if (str[i] != ':' || str[i + 1] != ':') continue;
		uint16_t alen = i;

		for (uint32_t a = 0; a < s->alias_count; a++) {
			ImportAlias *al = s->aliases + a;

			if (al->len == alen && memcmp(al->name, str, alen) == 0
					&& al->module < s->module_count
					&& !s->modules[al->module].c_namespace)
				r->import_used[al->module] = 1;
		}
		break;
	}
}

static void mark_plain_import (R2i *r, const char *str, uint16_t len, uint8_t type)
{
	if (type != NODE_ID && type != NODE_TYPE_REF && type != NODE_FN_CALL) return;
	if (!str || !len) return;
	mark_alias_import(r, str, len);
	for (uint32_t m = 0; m < r->sema->module_count; m++) {
		ImportModule *mod = r->sema->modules + m;

		if (mod->c_namespace) continue;
		for (uint16_t i = 0; i < mod->item_count; i++) {
			ImportedDecl *it = mod->items + i;

			if (it->len == len && memcmp(it->name, str, len) == 0) {
				r->import_used[m] = 1;
				break;
			}
		}
	}
}

static void mark_subtree_imports (R2i *r, uint32_t decl)
{
	uint32_t *list;
	uint32_t count;
	uint32_t *map;

	gather_ast(r, decl, &list, &count, &map);
	for (uint32_t i = 0; i < count; i++) {
		ASTNode *n = r->sema->ast->nodes + list[i];

		if (!tmpl_node_has_str(n->type, n->flags)) continue;
		if (!n->str) continue;
		mark_plain_import(r, n->str, n->len, n->type);
		if (n->type == NODE_FN_CALL)
			mark_alias_import(r, n->str, n->len);
	}
}

void r2i_mark_template_imports (R2i *r)
{
	Sema *s = r->sema;
	AST *ast = s->ast;

	if (!r->import_used || !s->module_count) return;
	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->flags & NODE_FLAG_IMPORTED) continue;
		if (n->type == NODE_FN_DEC && n->tmpl != NO_TMPL
				&& (n->flags & NODE_FLAG_PUB))
			mark_subtree_imports(r, idx);
		if (n->type == NODE_CLASS_DEC && (n->flags & NODE_FLAG_PUB)) {
			for (uint32_t m = n->child; m != NO_NODE;
					m = ast->nodes[m].next_bro) {
				ASTNode *fn = ast->nodes + m;
				if (fn->type == NODE_FN_DEC && fn->tmpl != NO_TMPL
						&& !(fn->flags & NODE_FLAG_PRIV))
					mark_subtree_imports(r, m);
			}
		}
	}
}
