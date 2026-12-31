#include <stdio.h>
#include <string.h>
#include <string.h>

#include "imports/internal.h"

#include "ir/ir.h"
#include "mangle/mangle.h"
#include "parser/common.h"
#include "parser/operators.h"
#include "sema/common.h"

static void rewrite_positions (AST *ast, uint32_t start, uint32_t use)
{
	uint16_t line = ast->nodes[use].line;
	uint16_t col = ast->nodes[use].col;

	for (uint32_t i = start; i < ast->count; i++) {
		ast->nodes[i].line = line;
		ast->nodes[i].col = col;
		ast->nodes[i].flags |= NODE_FLAG_IMPORT_BODY;
	}
}

static int decode_symbol(ImportModule *m, const char *sym, uint16_t len, const char *kind, const char **name, uint16_t *name_len)
{
	size_t klen = strlen(kind);
	size_t plen = 6u + klen + m->mod_len;

	if (len <= plen) return 0;
	if (memcmp(sym, "_r2_", 4) != 0 || memcmp(sym + 4, kind, klen) != 0
			|| sym[4 + klen] != '_'
			|| memcmp(sym + 5 + klen, m->mod, m->mod_len) != 0
			|| sym[5 + klen + m->mod_len] != '_') return 0;

	const char *p = sym + plen;
	const char *end = sym + len;
	uint32_t count = 0;

	if (p >= end || *p < '0' || *p > '9') return 0;
	while (p < end && *p >= '0' && *p <= '9') {
		count = count * 10u + (uint32_t)(*p - '0');
		if (count > UINT16_MAX) return 0;
		p++;
	}
	if ((size_t)(end - p) < count) return 0;
	if (end - p > count && (strcmp(kind, "pf") != 0 || p[count] != '_'
			|| (size_t)(end - p) < count + 2u
			|| p[count + 1] < '0' || p[count + 1] > '9')) return 0;
	*name = p;
	*name_len = (uint16_t)count;
	return 1;
}

static int is_init_name (ImportModule *m, const char *name, uint16_t len)
{
	static const char prefix[] = "__r2_init_";
	size_t plen = sizeof(prefix) - 1;

	if (len != plen + m->mod_len) return 0;
	if (memcmp(name, prefix, plen) != 0) return 0;
	return memcmp(name + plen, m->mod, m->mod_len) == 0;
}

static int is_destroy_name (ImportModule *m, const char *name, uint16_t len)
{
	static const char prefix[] = "__r2_destroy_";
	size_t plen = sizeof(prefix) - 1;

	if (len != plen + m->mod_len) return 0;
	if (memcmp(name, prefix, plen) != 0) return 0;
	return memcmp(name + plen, m->mod, m->mod_len) == 0;
}

static int plain_name (ASTNode *n, const char **name, uint16_t *len)
{
	if (n->type == NODE_FN_DEC && n->len >= 6 && memcmp(n->str, "_r2_d_", 6) == 0) {
		*name = n->str;
		*len = n->len;
		return 1;
	}
	if (n->flags & NODE_FLAG_EXPORT) {
		*name = n->str;
		*len = n->len;
		return 1;
	}
	if (n->type == NODE_EXTERN_FN_DEC || n->type == NODE_EXTERN_VAR_DEC) {
		*name = n->str;
		*len = n->len;
		return 1;
	}
	return 0;
}

static int decl_source_name (ImportLoader *l, ImportModule *m, ASTNode *n,
		const char **name, uint16_t *len)
{
	const char *kind = NULL;

	if (!n->str) return 0;
	if (plain_name(n, name, len)) return 1;
	switch (n->type)
	{
	case NODE_FN_DEC: kind = "pf"; break;
	case NODE_VAR_DEC: case NODE_ARR_DEC: kind = "pv"; break;
	case NODE_STRUCT_DEC: kind = (n->flags & NODE_FLAG_UNION) ? "u" : "s"; break;
	case NODE_CLASS_DEC: kind = "s"; break;
	case NODE_ENUM_DEC: kind = "e"; break;
	case NODE_TYPE_DEC: kind = "a"; break;
	case NODE_NEWTYPE_DEC: kind = "n"; break;
	default: return 0;
	}
	if (decode_symbol(m, n->str, n->len, kind, name, len)) return 1;
	fprintf(stderr, "Error: invalid .r2i symbol '%.*s'\n", (int)n->len, n->str);
	l->failed = 1;
	return 0;
}

static const char *method_link (Arena *a, const char *mod,
		const char *cls, uint16_t clen, ASTNode *fn)
{
	if (fn->op != OP_NONE)
		return mangle_class_special(a, mod, cls, clen, op_canon(fn->op));
	if (fn->flags & NODE_FLAG_INIT)
		return mangle_class_special(a, mod, cls, clen, "init");
	if (fn->flags & NODE_FLAG_DESTROY)
		return mangle_class_special(a, mod, cls, clen, "destroy");

	MangleName name = {
		.kind = "m", .mod = mod, .a = cls, .alen = clen,
		.b = fn->str, .blen = fn->len
	};

	return mangle_symbol(a, &name);
}

static void record_class_links (ImportLoader *l, ImportModule *m,
		uint32_t node, const char *name, uint16_t len)
{
	AST *ast = &l->c->parser.ast;
	ASTNode *cls = &ast->nodes[node];
	const char *mod = m->mod;

	for (uint32_t c = cls->child; c != NO_NODE; c = ast->nodes[c].next_bro) {
		ASTNode *fn = &ast->nodes[c];

		if (fn->type != NODE_FN_DEC) continue;
		ast->nodes[c].flags |= NODE_FLAG_IMPORTED;
		sema_add_import_link(&l->c->sema, c,
				method_link(&l->c->arena, mod, name, len, fn));
	}
}

void imports_add_item (Arena *a, ImportModule *m, ImportedDecl item)
{
	if (m->item_count >= UINT16_MAX) {
		fprintf(stderr, "Error: too many declarations in an imported module\n");
		return;
	}
	if (m->item_count >= m->item_cap) {
		uint16_t old = m->item_cap;
		uint32_t next = old ? (uint32_t)old << 1 : 8u;

		if (next > UINT16_MAX) next = UINT16_MAX;
		m->item_cap = (uint16_t)next;
		m->items = arena_realloc(a, m->items,
				sizeof(ImportedDecl) * old, sizeof(ImportedDecl) * m->item_cap);
	}
	m->items[m->item_count] = item;
	import_index_add(&m->item_index, a,
			import_name_hash(item.name, item.len), m->item_count);
	m->item_count++;
}

static void decl_position (ImportLoader *l, const char *name, uint16_t len, uint16_t *line, uint16_t *col)
{
	*line = 0;
	*col = 0;
	if (!l->header) return;
	for (uint32_t i = 0; i < l->header->pose_count; i++) {
		DeclPos *p = l->header->poses + i;
		if (p->len == len && memcmp(p->name, name, len) == 0) {
			*line = p->line;
			*col = p->col;
			return;
		}
	}
}

static void add_decl (ImportLoader *l, ImportModule *m, uint32_t node)
{
	ASTNode *n = &l->c->parser.ast.nodes[node];
	const char *name;
	uint16_t len;

	if (n->type == NODE_FN_DEC && n->str && is_init_name(m, n->str, n->len)) {
		m->init_node = node;
		return;
	}
	if (n->type == NODE_FN_DEC && n->str && is_destroy_name(m, n->str, n->len)) {
		m->destroy_node = node;
		return;
	}
	if (!decl_source_name(l, m, n, &name, &len)) return;
	ImportedDecl item = { .name = name, .len = len, .node = node };

	decl_position(l, name, len, &item.line, &item.col);
	imports_add_item(&l->c->arena, m, item);
	if (n->type == NODE_CLASS_DEC) record_class_links(l, m, node, name, len);
}

static void heap_attach (ImportLoader *l, const char *src, uint32_t first)
{
	AST *ast = &l->c->parser.ast;
	const char *p = src;

	while (*p) {
		const char *end = strchr(p, '\n');
		const char *q = p;

		if (!end) end = p + strlen(p);
		while (q < end && (*q == ' ' || *q == '\t' || *q == '\r')) q++;
		if ((size_t)(end - q) > 14 && memcmp(q, "// owns-heap: ", 14) == 0) {
			const char *name = q + 14;
			size_t nlen = (size_t)(end - name);

			while (nlen && (name[nlen - 1] == ' ' || name[nlen - 1] == '\t'
					|| name[nlen - 1] == '\r')) nlen--;
			for (uint32_t node = first; node != NO_NODE;
					node = ast->nodes[node].next_bro) {
				ASTNode *decl = ast->nodes + node;

				if (decl->type != NODE_VAR_DEC && decl->type != NODE_ARR_DEC) continue;
				if (decl->len == nlen && memcmp(decl->str, name, nlen) == 0) {
					decl->op = 1;
					break;
				}
			}
		}
		p = *end ? end + 1 : end;
	}
}

static void add_global_release (Sema *s, uint32_t node, const char *sym, size_t len)
{
	if (s->global_release_count == s->global_release_cap) {
		uint32_t cap = s->global_release_cap ? s->global_release_cap * 2 : 8;

		s->global_releases = arena_realloc(s->arena, s->global_releases,
				sizeof(GlobalRelease) * s->global_release_cap,
				sizeof(GlobalRelease) * cap);
		s->global_release_cap = cap;
	}
	char *copy = arena_alloc(s->arena, len + 1);

	memcpy(copy, sym, len);
	copy[len] = '\0';
	s->global_releases[s->global_release_count++] = (GlobalRelease){ node, copy };
}

static void release_attach (ImportLoader *l, const char *src, uint32_t first)
{
	AST *ast = &l->c->parser.ast;
	const char *p = src;

	while (*p) {
		const char *end = strchr(p, '\n');
		const char *q = p;

		if (!end) end = p + strlen(p);
		while (q < end && (*q == ' ' || *q == '\t' || *q == '\r')) q++;
		if ((size_t)(end - q) > 12 && memcmp(q, "// release: ", 12) == 0) {
			const char *name = q + 12;
			const char *sp = memchr(name, ' ', (size_t)(end - name));

			if (sp && sp > name && sp + 1 < end) {
				size_t nlen = (size_t)(sp - name);
				const char *sym = sp + 1;
				size_t slen = (size_t)(end - sym);

				while (slen && (sym[slen - 1] == ' ' || sym[slen - 1] == '\t'
						|| sym[slen - 1] == '\r')) slen--;
				for (uint32_t node = first; node != NO_NODE;
						node = ast->nodes[node].next_bro) {
					ASTNode *decl = ast->nodes + node;

					if (decl->type != NODE_VAR_DEC && decl->type != NODE_ARR_DEC) continue;
					if (decl->len == nlen && memcmp(decl->str, name, nlen) == 0) {
						add_global_release(&l->c->sema, node, sym, slen);
						break;
					}
				}
			}
		}
		p = *end ? end + 1 : end;
	}
}

static int fx_code_of (const char *name, size_t len)
{
	static const struct {
		const char *name;
		uint8_t code;
	} tab[] = {
		{ "escape", IR_EFFECT_ESCAPE }, { "none", IR_EFFECT_NONE },
		{ "released", IR_EFFECT_RELEASED }, { "dropped", IR_EFFECT_DROPPED },
		{ "reinit", IR_EFFECT_REINIT },
		{ "maybe", IR_EFFECT_MAYBE_RELEASED }
	};

	for (uint32_t i = 0; i < sizeof(tab) / sizeof(tab[0]); i++) {
		size_t n = strlen(tab[i].name);

		if (n == len && memcmp(name, tab[i].name, len) == 0)
			return tab[i].code;
	}
	return -1;
}

static int fx_token (const char **pp, const char *end, const char **tok, size_t *len)
{
	const char *p = *pp;

	while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) p++;
	if (p >= end) return 0;
	const char *s = p;

	while (p < end && *p != ' ' && *p != '\t' && *p != '\r') p++;
	*tok = s;
	*len = (size_t)(p - s);
	*pp = p;
	return 1;
}

static ImportFx *fx_get_or_add (ImportLoader *l, const char *sym, size_t len)
{
	Sema *s = &l->c->sema;
	ImportFx *found = sema_find_import_fx(s, sym, (uint16_t)len);

	if (found) return found;
	if (s->import_fx_count >= s->import_fx_cap) {
		uint32_t old = s->import_fx_cap;
		uint32_t cap = old ? old * 2 : 8;

		s->import_fx = arena_realloc(s->arena, s->import_fx, sizeof(ImportFx) * old, sizeof(ImportFx) * cap);
		s->import_fx_cap = cap;
	}
	ImportFx *fx = s->import_fx + s->import_fx_count++;

	memset(fx, 0, sizeof(*fx));
	fx->sym = arena_alloc(s->arena, len + 1);
	memcpy(fx->sym, sym, len);
	fx->sym[len] = '\0';
	fx->sym_len = (uint16_t)len;
	return fx;
}

static int fx_ensure_slots (Sema *s, ImportFx *fx, uint32_t count)
{
	if (count <= fx->effect_count) return 1;
	if (count > UINT16_MAX) return 0;
	uint8_t *eff = arena_alloc(s->arena, count);

	memset(eff, IR_EFFECT_ESCAPE, count);
	if (fx->effects)
		memcpy(eff, fx->effects, fx->effect_count);
	fx->effects = eff;
	fx->effect_count = (uint16_t)count;
	return 1;
}

static int fx_ensure_rets (Sema *s, ImportFx *fx, uint32_t count)
{
	if (count <= fx->ret_count) return 1;
	if (count > UINT16_MAX) return 0;
	uint8_t *present = arena_alloc(s->arena, count);
	char **names = arena_alloc(s->arena, sizeof(char *) * count);
	uint16_t *lens = arena_alloc(s->arena, sizeof(uint16_t) * count);

	memset(present, 0, count);
	memset(names, 0, sizeof(char *) * count);
	memset(lens, 0, sizeof(uint16_t) * count);
	if (fx->ret_present) {
		memcpy(present, fx->ret_present, fx->ret_count);
		memcpy(names, fx->ret_destroy, sizeof(char *) * fx->ret_count);
		memcpy(lens, fx->ret_destroy_len, sizeof(uint16_t) * fx->ret_count);
	}
	fx->ret_present = present;
	fx->ret_destroy = names;
	fx->ret_destroy_len = lens;
	fx->ret_count = (uint16_t)count;
	return 1;
}

static uint32_t fx_key_slot (const char *tok, size_t len, const char **val, size_t *vlen)
{
	const char *eq = memchr(tok, '=', len);

	if (!eq || eq == tok) return UINT32_MAX;
	uint32_t slot = 0;

	for (const char *p = tok; p < eq; p++) {
		if (*p < '0' || *p > '9') return UINT32_MAX;
		slot = slot * 10u + (uint32_t)(*p - '0');
		if (slot > UINT16_MAX) return UINT32_MAX;
	}
	*val = eq + 1;
	*vlen = len - (size_t)(eq + 1 - tok);
	return slot;
}

static void fx_parse_kv (ImportLoader *l, ImportFx *fx, const char *tok, size_t len, int ret)
{
	const char *val;
	size_t vlen;
	uint32_t slot = fx_key_slot(tok, len, &val, &vlen);

	if (slot == UINT32_MAX || !vlen) return;
	if (!ret) {
		int code = fx_code_of(val, vlen);

		if (code < 0) return;
		if (!fx_ensure_slots(&l->c->sema, fx, slot + 1)) return;
		fx->effects[slot] = (uint8_t)code;
		return;
	}
	if (!fx_ensure_rets(&l->c->sema, fx, slot + 1)) return;
	char *name = arena_alloc(l->c->sema.arena, vlen + 1);

	memcpy(name, val, vlen);
	name[vlen] = '\0';
	fx->ret_destroy[slot] = name;
	fx->ret_destroy_len[slot] = (uint16_t)vlen;
	fx->ret_present[slot] = 1;
}

static void fx_parse_line (ImportLoader *l, const char *body, const char *end, int ret)
{
	const char *p = body;
	const char *tok;
	size_t len;

	if (!fx_token(&p, end, &tok, &len)) return;
	ImportFx *fx = fx_get_or_add(l, tok, len);

	if (!fx) return;
	if (!ret) {
		fx->has_fx = 1;
		while (fx_token(&p, end, &tok, &len)) {
			if (len > 3 && memcmp(tok, "va=", 3) == 0) {
				int code = fx_code_of(tok + 3, len - 3);

				if (code >= 0) {
					fx->has_vararg = 1;
					fx->vararg_effect = (uint8_t)code;
				}
				continue;
			}
			fx_parse_kv(l, fx, tok, len, 0);
		}
		return;
	}
	while (fx_token(&p, end, &tok, &len))
		fx_parse_kv(l, fx, tok, len, 1);
}

static void fx_parse_alias (ImportLoader *l, const char *body, const char *end)
{
	const char *p = body;
	const char *tok;
	size_t len;

	if (!fx_token(&p, end, &tok, &len)) return;
	ImportFx *fx = fx_get_or_add(l, tok, len);

	if (!fx || !fx_token(&p, end, &tok, &len)) return;
	uint32_t val = 0;

	for (size_t i = 0; i < len; i++) {
		if (tok[i] < '0' || tok[i] > '9') return;
		val = val * 10u + (uint32_t)(tok[i] - '0');
		if (val > UINT16_MAX) return;
	}
	fx->has_ret_alias = 1;
	fx->ret_alias = (uint16_t)val;
}

static int ret_effect_code (const char *name, size_t len)
{
	if (len == 4 && memcmp(name, "none", 4) == 0) return IR_RET_NONE;
	if (len == 7 && memcmp(name, "release", 7) == 0) return IR_RET_RELEASE;
	if (len == 6 && memcmp(name, "delete", 6) == 0) return IR_RET_DELETE;
	if (len == 4 && memcmp(name, "drop", 4) == 0) return IR_RET_DROP;
	return -1;
}

static void fx_parse_ret_effect (ImportLoader *l, const char *body, const char *end)
{
	const char *p = body;
	const char *tok;
	size_t len;

	if (!fx_token(&p, end, &tok, &len)) return;
	ImportFx *fx = fx_get_or_add(l, tok, len);

	if (!fx || !fx_token(&p, end, &tok, &len)) return;
	int eff = ret_effect_code(tok, len);

	if (eff < 0) return;
	fx->has_ret_effect = 1;
	fx->ret_effect = (uint8_t)eff;
	fx->ret_release = NULL;
	fx->ret_release_len = 0;
	if (!fx_token(&p, end, &tok, &len)) return;
	if (len == 1 && tok[0] == '-') return;
	char *rel = arena_alloc(l->c->sema.arena, len + 1);

	memcpy(rel, tok, len);
	rel[len] = '\0';
	fx->ret_release = rel;
	fx->ret_release_len = (uint16_t)len;
}

static int fx_ensure_param_rels (Sema *s, ImportFx *fx, uint32_t count)
{
	if (count <= fx->param_rel_count) return 1;
	if (count > UINT16_MAX) return 0;
	char **rels = arena_alloc(s->arena, sizeof(char *) * count);
	uint16_t *lens = arena_alloc(s->arena, sizeof(uint16_t) * count);
	uint8_t *own = arena_alloc(s->arena, count);

	memset(rels, 0, sizeof(char *) * count);
	memset(lens, 0, sizeof(uint16_t) * count);
	memset(own, 0, count);
	if (fx->param_releases) {
		memcpy(rels, fx->param_releases, sizeof(char *) * fx->param_rel_count);
		memcpy(lens, fx->param_release_len, sizeof(uint16_t) * fx->param_rel_count);
		memcpy(own, fx->param_own_fn, fx->param_rel_count);
	}
	fx->param_releases = rels;
	fx->param_release_len = lens;
	fx->param_own_fn = own;
	fx->param_rel_count = (uint16_t)count;
	return 1;
}

static void fx_parse_param_rel (ImportLoader *l, const char *body, const char *end)
{
	const char *p = body;
	const char *tok;
	size_t len;

	if (!fx_token(&p, end, &tok, &len)) return;
	ImportFx *fx = fx_get_or_add(l, tok, len);

	if (!fx) return;
	while (fx_token(&p, end, &tok, &len)) {
		const char *val;
		size_t vlen;
		uint32_t slot = fx_key_slot(tok, len, &val, &vlen);

		if (slot == UINT32_MAX || vlen < 2 || (val[0] != '0' && val[0] != '1')
				|| val[1] != ':') continue;
		if (!fx_ensure_param_rels(&l->c->sema, fx, slot + 1)) continue;
		fx->param_own_fn[slot] = val[0] == '1';
		const char *rel = val + 2;
		size_t rlen = vlen - 2;

		if (rlen == 1 && rel[0] == '-') continue;
		char *copy = arena_alloc(l->c->sema.arena, rlen + 1);

		memcpy(copy, rel, rlen);
		copy[rlen] = '\0';
		fx->param_releases[slot] = copy;
		fx->param_release_len[slot] = (uint16_t)rlen;
	}
}

static void import_fx_attach (ImportLoader *l, const char *src)
{
	static const char fx_prefix[] = "// fx: ";
	static const char ret_prefix[] = "// ret-destroy: ";
	static const char alias_prefix[] = "// ret-alias: ";
	static const char effect_prefix[] = "// ret-effect: ";
	static const char prel_prefix[] = "// param-rel: ";
	const char *p = src;

	while (*p) {
		const char *end = strchr(p, '\n');
		const char *q = p;

		if (!end) end = p + strlen(p);
		while (q < end && (*q == ' ' || *q == '\t' || *q == '\r')) q++;
		size_t rest = (size_t)(end - q);

		if (rest >= sizeof(fx_prefix) - 1 && memcmp(q, fx_prefix, sizeof(fx_prefix) - 1) == 0)
			fx_parse_line(l, q + sizeof(fx_prefix) - 1, end, 0);
		else if (rest >= sizeof(ret_prefix) - 1 && memcmp(q, ret_prefix, sizeof(ret_prefix) - 1) == 0)
			fx_parse_line(l, q + sizeof(ret_prefix) - 1, end, 1);
		else if (rest >= sizeof(alias_prefix) - 1 && memcmp(q, alias_prefix, sizeof(alias_prefix) - 1) == 0)
			fx_parse_alias(l, q + sizeof(alias_prefix) - 1, end);
		else if (rest >= sizeof(effect_prefix) - 1 && memcmp(q, effect_prefix, sizeof(effect_prefix) - 1) == 0)
			fx_parse_ret_effect(l, q + sizeof(effect_prefix) - 1, end);
		else if (rest >= sizeof(prel_prefix) - 1 && memcmp(q, prel_prefix, sizeof(prel_prefix) - 1) == 0)
			fx_parse_param_rel(l, q + sizeof(prel_prefix) - 1, end);
		p = *end ? end + 1 : end;
	}
}

static int collect_body_decls (ImportLoader *l, uint32_t module_idx, uint32_t first, const char *path)
{
	AST *ast = &l->c->parser.ast;
	ImportModule *m = l->c->sema.modules + module_idx;

	for (uint32_t node = first; node != NO_NODE; node = ast->nodes[node].next_bro) {
		ast->nodes[node].flags |= NODE_FLAG_IMPORTED;
		ASTNode *n = ast->nodes + node;
		for (uint32_t h = 0; h < l->hidden_count; h++) {
			HiddenName *hn = l->hidden + h;
			if (n->str && n->len == hn->tlen
					&& memcmp(n->str, hn->target, n->len) == 0) {
				n->flags &= (uint16_t)~NODE_FLAG_PUB;
				if (n->type == NODE_CLASS_DEC)
					record_class_links(l, m, node, hn->source, hn->slen);
				ImportedDecl item = { hn->source, hn->slen, node, 0, 0, 1 };
				imports_add_item(&l->c->arena, m, item);
				n = NULL;
				break;
			}
		}
		if (!n) continue;
		add_decl(l, m, node);
	}
	if (m->has_init && m->init_node == NO_NODE) {
		fprintf(stderr, "Error: invalid .r2i file '%s': missing __r2_init prototype\n", path);
		l->failed = 1;
		return 1;
	}
	if (m->has_destroy && m->destroy_node == NO_NODE) {
		fprintf(stderr, "Error: invalid .r2i file '%s': missing __r2_destroy prototype\n", path);
		l->failed = 1;
		return 1;
	}
	return 0;
}

static int collect_c_block (ImportLoader *l, ImportModule *m, uint32_t first)
{
	Compiler *c = l->c;
	AST *ast = &c->parser.ast;

	for (uint32_t node = first; node != NO_NODE; node = ast->nodes[node].next_bro) {
		ASTNode *n = ast->nodes + node;
		const char *name;
		uint16_t len;

		ast->nodes[node].flags |= NODE_FLAG_IMPORTED | NODE_FLAG_C_IMPORT;
		if (!n->str || !decode_symbol(m, n->str, n->len, "c", &name, &len)) {
			fprintf(stderr, "Error: invalid .r2i C declaration '%.*s'\n",
					(int)n->len, n->str ? n->str : "");
			l->failed = 1;
			return 1;
		}
		if (n->type == NODE_EXTERN_FN_DEC || n->type == NODE_EXTERN_VAR_DEC) {
			char *link = arena_alloc(&c->arena, (size_t)len + 1);

			memcpy(link, name, len);
			link[len] = '\0';
			sema_add_import_link(&c->sema, node, link);
		}
		ImportedDecl item = { name, len, node, 0, 0, 0 };

		imports_add_item(&c->arena, m, item);
	}
	return 0;
}

int import_parse_c_block (ImportLoader *l, uint32_t module_idx, char *src, const char *path, uint32_t use)
{
	Compiler *c = l->c;
	AST *ast = &c->parser.ast;
	ImportModule *m = c->sema.modules + module_idx;
	ErrorReporter er;
	Lexer lex;
	Parser p;

	error_init(&er, path, src, &c->arena);
	init_lexer(&lex, src, &c->arena, &er);
	lex.r2i_mode = 1;
	uint32_t start = ast->count;
	uint32_t last = root_last_child(ast);

	init_parser_shared(&p, &lex, c->parser.arena, &er, ast);
	p.type_fx = c->parser.type_fx;
	p.type_fx_count = c->parser.type_fx_count;
	p.type_fx_cap = c->parser.type_fx_cap;
	parse(&p);
	c->parser.ast = p.ast;
	c->parser.type_fx = p.type_fx;
	c->parser.type_fx_count = p.type_fx_count;
	c->parser.type_fx_cap = p.type_fx_cap;
	ast = &c->parser.ast;
	if (er.err_count) {
		l->failed = 1;
		return 1;
	}
	rewrite_positions(ast, start, use);
	uint32_t first = last == NO_NODE ? ast->nodes[0].child
			: ast->nodes[last].next_bro;

	return collect_c_block(l, m, first);
}

int import_parse_body (ImportLoader *l, uint32_t module_idx, char *src, const char *path, uint32_t use)
{
	Compiler *c = l->c;
	AST *ast = &c->parser.ast;
	ErrorReporter er;
	Lexer lex;
	Parser p;

	if (import_prepare_hidden(l, src)) {
		l->failed = 1;
		return 1;
	}
	error_init(&er, path, src, &c->arena);
	init_lexer(&lex, src, &c->arena, &er);
	lex.r2i_mode = 1;
	uint32_t start = ast->count;
	uint32_t last = root_last_child(ast);

	init_parser_shared(&p, &lex, c->parser.arena, &er, ast);
	p.type_fx = c->parser.type_fx;
	p.type_fx_count = c->parser.type_fx_count;
	p.type_fx_cap = c->parser.type_fx_cap;
	parse(&p);
	c->parser.ast = p.ast;
	c->parser.type_fx = p.type_fx;
	c->parser.type_fx_count = p.type_fx_count;
	c->parser.type_fx_cap = p.type_fx_cap;
	ast = &c->parser.ast;
	if (er.err_count) {
		l->failed = 1;
		return 1;
	}

	uint32_t first = last == NO_NODE ? ast->nodes[0].child
			: ast->nodes[last].next_bro;

	heap_attach(l, src, first);
	release_attach(l, src, first);
	import_fx_attach(l, src);
	rewrite_positions(ast, start, use);
	if (collect_body_decls(l, module_idx, first, path)) return 1;
	return import_load_templates(l, module_idx, src, use);
}
