#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imports/internal.h"
#include "parser/common.h"
#include "sema/common.h"
#include "sema/tmpl.h"

typedef struct TmpNodeRec {
	uint32_t type, op, fx, virt, flags;
	uint32_t line, col, len, vslot;
	uint32_t type_ref, data_type;
	uint32_t child, next, sym, tmpl;
	uint64_t u64;
	const char *str_hex;
	uint32_t str_hex_len;
} TmpNodeRec;

typedef struct TmpLineRec {
	uint16_t line;
	const char *hex;
	uint16_t hex_len;
} TmpLineRec;

typedef struct TmpFxRec {
	uint32_t node;
	uint16_t level;
	uint8_t mark;
	const char *fn;
	uint16_t fn_len;
} TmpFxRec;

typedef struct TmpRec {
	const char *mod;
	uint16_t mod_len;
	const char *hash;
	uint16_t hash_len;
	const char *owner;
	uint16_t owner_len;
	char *file;
	uint16_t file_len;
	int is_method;
	int hidden;
	uint32_t root_local;
	uint32_t declared_count;
	TmpNodeRec *nodes;
	uint32_t node_count;
	uint32_t node_cap;
	TmpLineRec *lines;
	uint32_t line_count;
	uint32_t line_cap;
	TmpFxRec *fxs;
	uint32_t fx_count;
	uint32_t fx_cap;
} TmpRec;

static int hex_val (char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static char *hex_decode (Arena *a, const char *s, size_t n, uint16_t *out_len)
{
	if (n % 2) return NULL;
	size_t len = n / 2;

	if (len > UINT16_MAX) return NULL;
	char *out = arena_alloc(a, len + 1);

	for (size_t i = 0; i < len; i++) {
		int hi = hex_val(s[i * 2]);
		int lo = hex_val(s[i * 2 + 1]);

		if (hi < 0 || lo < 0) return NULL;
		out[i] = (char)((hi << 4) | lo);
	}
	out[len] = '\0';
	*out_len = (uint16_t)len;
	return out;
}

static inline const char *skip_ws (const char *p, const char *end)
{
	while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) p++;
	return p;
}

static int read_tok (const char **pp, const char *end, const char **tok, size_t *len)
{
	const char *p = skip_ws(*pp, end);

	if (p >= end) return 0;
	const char *s = p;

	while (p < end && *p != ' ' && *p != '\t' && *p != '\r') p++;
	*tok = s;
	*len = (size_t)(p - s);
	*pp = p;
	return 1;
}

static int read_num (const char **pp, const char *end, uint64_t *out)
{
	const char *tok;
	size_t len;

	if (!read_tok(pp, end, &tok, &len)) return 0;
	uint64_t v = 0;

	for (size_t i = 0; i < len; i++) {
		if (tok[i] < '0' || tok[i] > '9') return 0;
		v = v * 10u + (uint64_t)(tok[i] - '0');
	}
	*out = v;
	return 1;
}

static int line_prefix (const char *line, size_t len, const char *prefix)
{
	size_t i = 0;
	size_t plen = strlen(prefix);

	while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
	if (len - i < plen) return 0;
	return memcmp(line + i, prefix, plen) == 0;
}

static int hidden_push (ImportLoader *l, const char *src, size_t slen, const char *dst, size_t dlen)
{
	if (l->hidden_count >= l->hidden_cap) {
		uint32_t old = l->hidden_cap;
		uint32_t cap = old ? old << 1 : 8;

		l->hidden = arena_realloc(&l->c->arena, l->hidden, sizeof(HiddenName) * old, sizeof(HiddenName) * cap);
		l->hidden_cap = cap;
	}
	uint16_t sl = 0, dl = 0;
	char *sc = hex_decode(&l->c->arena, src, slen, &sl);
	char *dc = hex_decode(&l->c->arena, dst, dlen, &dl);

	if (!sc || !dc) return 1;
	l->hidden[l->hidden_count++] = (HiddenName){ sc, sl, dc, dl };
	return 0;
}

int import_prepare_hidden (ImportLoader *l, const char *src)
{
	l->hidden_count = 0;
	const char *p = src;

	while (*p) {
		const char *end = strchr(p, '\n');
		if (!end) end = p + strlen(p);
		size_t len = (size_t)(end - p);

		if (line_prefix(p, len, "// r2i-hidden: ")) {
			const char *q = p + len;
			const char *body = p;
			size_t plen = strlen("// r2i-hidden: ");

			while (body < q && (*body == ' ' || *body == '\t')) body++;
			body += plen;
			const char *t1, *t2;
			size_t l1, l2;

			if (!read_tok(&body, q, &t1, &l1)
					|| !read_tok(&body, q, &t2, &l2)
					|| hidden_push(l, t1, l1, t2, l2)) {
				fprintf(stderr, "Error: invalid hidden template metadata\n");
				return 1;
			}
		}
		p = *end ? end + 1 : end;
	}
	return 0;
}

static void tmp_nodes_push (TmpRec *rec, Arena *a, const TmpNodeRec *n)
{
	if (rec->node_count >= rec->node_cap) {
		uint32_t old = rec->node_cap;
		uint32_t cap = old ? old << 1 : 32;

		rec->nodes = arena_realloc(a, rec->nodes, sizeof(TmpNodeRec) * old, sizeof(TmpNodeRec) * cap);
		rec->node_cap = cap;
	}
	rec->nodes[rec->node_count++] = *n;
}

static void tmp_lines_push (TmpRec *rec, Arena *a, const TmpLineRec *ln)
{
	if (rec->line_count >= rec->line_cap) {
		uint32_t old = rec->line_cap;
		uint32_t cap = old ? old << 1 : 16;

		rec->lines = arena_realloc(a, rec->lines, sizeof(TmpLineRec) * old, sizeof(TmpLineRec) * cap);
		rec->line_cap = cap;
	}
	rec->lines[rec->line_count++] = *ln;
}

static void tmp_fx_push (TmpRec *rec, Arena *a, const TmpFxRec *fx)
{
	if (rec->fx_count >= rec->fx_cap) {
		uint32_t old = rec->fx_cap;
		uint32_t cap = old ? old << 1 : 8;

		rec->fxs = arena_realloc(a, rec->fxs, sizeof(TmpFxRec) * old, sizeof(TmpFxRec) * cap);
		rec->fx_cap = cap;
	}
	rec->fxs[rec->fx_count++] = *fx;
}

static int parse_tpl_node (Arena *a, TmpRec *rec, const char *p, const char *end)
{
	const char *tok;
	size_t tlen;
	uint64_t v[17];
	TmpNodeRec n;

	for (int i = 0; i < 17; i++) {
		if (!read_num(&p, end, &v[i])) return 0;
	}
	memset(&n, 0, sizeof(n));
	n.type = (uint32_t)v[1];
	n.op = (uint32_t)v[2];
	n.fx = (uint32_t)v[3];
	n.virt = (uint32_t)v[4];
	n.flags = (uint32_t)v[5];
	n.line = (uint32_t)v[6];
	n.col = (uint32_t)v[7];
	n.len = (uint32_t)v[8];
	n.vslot = (uint32_t)v[9];
	n.type_ref = (uint32_t)v[10];
	n.data_type = (uint32_t)v[11];
	n.child = (uint32_t)v[12];
	n.next = (uint32_t)v[13];
	n.sym = (uint32_t)v[14];
	n.tmpl = (uint32_t)v[15];
	n.u64 = v[16];
	if (read_tok(&p, end, &tok, &tlen)) {
		n.str_hex = tok;
		n.str_hex_len = (uint32_t)tlen;
	}
	tmp_nodes_push(rec, a, &n);
	(void)rec;
	return 1;
}

static uint32_t ast_reserve_nodes (Compiler *c, uint32_t count)
{
	AST *ast = &c->parser.ast;
	uint32_t base = ast->count;

	if (ast->count + count > ast->cap) {
		uint32_t old = ast->cap;
		uint32_t cap = old ? old : 64;

		while (cap < ast->count + count) cap <<= 1;
		ast->nodes = arena_realloc(c->parser.arena, ast->nodes, sizeof(ASTNode) * old, sizeof(ASTNode) * cap);
		ast->cap = cap;
	}
	ast->count += count;
	return base;
}

static int tmpl_node_has_str (uint32_t type, uint32_t flags)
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

static int u64_is_ref (uint32_t type, uint32_t flags)
{
	switch (type)
	{
	case NODE_INDEX_INIT: case NODE_DEFER: case NODE_RESET:
		return 1;
	case NODE_NEW_CTOR:
		return (flags & NODE_FLAG_CUSTOM_ALLOC) != 0;
	case NODE_FN_CALL:
		return (flags & NODE_FLAG_INDIRECT) != 0;
	default:
		return 0;
	}
}

static char *build_fake_src (Compiler *c, TmpRec *rec, uint16_t *out_len)
{
	uint32_t maxline = 0;

	for (uint32_t i = 0; i < rec->line_count; i++)
		if (rec->lines[i].line > maxline) maxline = rec->lines[i].line;
	if (!maxline) return NULL;
	size_t total = maxline + 1;

	for (uint32_t i = 0; i < rec->line_count; i++)
		total += rec->lines[i].hex_len / 2;
	char *buf = arena_alloc(&c->arena, total);
	size_t at = 0;

	for (uint32_t ln = 1; ln <= maxline; ln++) {
		const char *hex = NULL;
		uint16_t hlen = 0;

		for (uint32_t i = 0; i < rec->line_count; i++)
			if (rec->lines[i].line == ln) {
				hex = rec->lines[i].hex;
				hlen = rec->lines[i].hex_len;
				break;
			}
		if (hex && hlen) {
			uint16_t dlen = 0;
			char *dec = hex_decode(&c->arena, hex, hlen, &dlen);

			if (dec) {
				memcpy(buf + at, dec, dlen);
				at += dlen;
			}
		}
		buf[at++] = '\n';
	}
	buf[at] = '\0';
	if (out_len) *out_len = (uint16_t)at;
	return buf;
}

static uint32_t find_class_node (ImportLoader *l, uint32_t module_idx, const char *name, uint16_t len)
{
	AST *ast = &l->c->parser.ast;
	ImportModule *m = l->c->sema.modules + module_idx;

	for (uint16_t i = 0; i < m->item_count; i++) {
		ImportedDecl *it = m->items + i;

		if (it->len != len || memcmp(it->name, name, len)) continue;
		if (ast->nodes[it->node].type == NODE_CLASS_DEC) return it->node;
	}
	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type != NODE_CLASS_DEC) continue;
		if (n->str && n->len == len && memcmp(n->str, name, len) == 0) return idx;
	}
	return NO_NODE;
}

static int tpl_fill_text (Compiler *c, ASTNode *n, TmpNodeRec *src)
{
	if (!tmpl_node_has_str(src->type, src->flags)) return 0;
	if (src->str_hex && src->str_hex_len) {
		uint16_t slen = 0;

		n->str = hex_decode(&c->arena, src->str_hex, src->str_hex_len, &slen);
		return n->str ? 0 : 1;
	}
	n->str = arena_alloc(&c->arena, 1);
	n->str[0] = '\0';
	return 0;
}

static int tpl_fill_node (Compiler *c, uint32_t base, uint32_t idx, TmpRec *rec, ASTNode *out)
{
	TmpNodeRec *src = rec->nodes + idx;
	ASTNode n = {0};

	n.type = (uint8_t)src->type;
	n.op = (uint8_t)src->op;
	n.fx = (uint8_t)src->fx;
	n.virt = (uint8_t)src->virt;
	n.flags = (uint16_t)src->flags;
	n.line = (uint16_t)src->line;
	n.col = (uint16_t)src->col;
	n.len = (uint16_t)src->len;
	n.vslot = (uint16_t)src->vslot;
	n.data_type = (TypeId)src->data_type;
	n.child = src->child == NO_NODE ? NO_NODE : base + src->child;
	n.next_bro = src->next == NO_NODE ? NO_NODE : base + src->next;
	n.tmpl = src->tmpl == NO_NODE ? NO_TMPL : base + src->tmpl;
	n.sym = src->sym;
	if (src->type_ref != NO_NODE) {
		if (src->type_ref <= idx || src->type_ref - idx > UINT16_MAX) {
			fprintf(stderr, "Error: invalid type reference in template\n");
			return 1;
		}
		n.type_node = (uint16_t)(src->type_ref - idx);
	} else n.type_node = NO_TYPE_NODE;
	if (u64_is_ref(src->type, src->flags)) {
		n.u64 = src->u64 == NO_NODE ? NO_NODE : base + (uint32_t)src->u64;
	} else if (tmpl_node_has_str(src->type, src->flags)) n.u64 = 0;
	else n.u64 = src->u64;
	if (tpl_fill_text(c, &n, src)) return 1;
	*out = n;
	return 0;
}

static int tpl_attach_root (ImportLoader *l, uint32_t module_idx, TmpRec *rec, uint32_t root)
{
	Compiler *c = l->c;
	AST *ast = &c->parser.ast;

	ast->nodes[root].sym = NO_SYMBOL;
	ast->nodes[root].flags |= NODE_FLAG_IMPORTED;
	if (rec->hidden) ast->nodes[root].flags &= (uint16_t)~NODE_FLAG_PUB;
	ast->nodes[root].next_bro = NO_NODE;
	if (rec->is_method) {
		uint32_t cidx = find_class_node(l, module_idx, rec->owner, rec->owner_len);

		if (cidx == NO_NODE) {
			fprintf(stderr, "Error: template method class not found in .r2i\n");
			return 1;
		}
		uint32_t *link = &ast->nodes[cidx].child;
		while (*link != NO_NODE) link = &ast->nodes[*link].next_bro;
		*link = root;
		return 0;
	}
	uint32_t tail = root_last_child(ast);
	if (tail == NO_NODE) ast->nodes[0].child = root;
	else ast->nodes[tail].next_bro = root;
	ImportModule *m = c->sema.modules + module_idx;
	ASTNode *rn = ast->nodes + root;
	ImportedDecl item = { rn->str, rn->len, root, rn->line, rn->col, (uint8_t)rec->hidden };
	imports_add_item(&c->arena, m, item);
	return 0;
}

static void tpl_register_origin (Compiler *c, uint32_t module_idx, TmpRec *rec, uint32_t root)
{
	char *mod = arena_alloc(&c->arena, rec->mod_len + 1);
	char *hash = arena_alloc(&c->arena, rec->hash_len + 1);

	memcpy(mod, rec->mod, rec->mod_len);
	mod[rec->mod_len] = '\0';
	memcpy(hash, rec->hash, rec->hash_len);
	hash[rec->hash_len] = '\0';
	tmpl_register_info(&c->sema, root, module_idx, mod, hash, (uint8_t)rec->is_method);
	if (rec->line_count) {
		char *fake = build_fake_src(c, rec, NULL);
		const char *file = rec->file ? rec->file : "";
		if (fake) tmpl_attach_origin(&c->sema, root, file, fake);
	}
}

static void add_parser_type_fx (Compiler *c, uint32_t node, uint16_t level, uint8_t mark, const char *fn, uint16_t fn_len)
{
	Parser *p = &c->parser;

	if (p->type_fx_count >= p->type_fx_cap) {
		uint32_t old = p->type_fx_cap;
		uint32_t cap = old ? old << 1 : 8;

		p->type_fx = arena_realloc(p->arena, p->type_fx, sizeof(TypeFx) * old, sizeof(TypeFx) * cap);
		p->type_fx_cap = cap;
	}
	uint32_t at = p->type_fx_count;

	while (at > 0 && p->type_fx[at - 1].node > node) {
		p->type_fx[at] = p->type_fx[at - 1];
		at--;
	}
	p->type_fx[at] = (TypeFx){ node, fn, fn_len, level, mark };
	p->type_fx_count++;
}

static int finalize_tpl_record (ImportLoader *l, uint32_t module_idx, TmpRec *rec)
{
	Compiler *c = l->c;
	AST *ast = &c->parser.ast;

	if (rec->node_count != rec->declared_count || rec->root_local >= rec->node_count || rec->node_count > UINT16_MAX) {
		fprintf(stderr, "Error: invalid template record in .r2i\n");
		return 1;
	}
	uint32_t base = ast_reserve_nodes(c, rec->node_count);
	for (uint32_t i = 0; i < rec->node_count; i++)
		if (tpl_fill_node(c, base, i, rec, &ast->nodes[base + i])) return 1;
	for (uint32_t i = 0; i < rec->fx_count; i++) {
		TmpFxRec *fx = rec->fxs + i;

		if (fx->node >= rec->node_count) return 1;
		add_parser_type_fx(c, base + fx->node, fx->level, fx->mark, fx->fn, fx->fn_len);
	}
	uint32_t root = base + rec->root_local;
	if (tpl_attach_root(l, module_idx, rec, root)) return 1;
	tpl_register_origin(c, module_idx, rec, root);
	return 0;
}

static int parse_tpl_decl (ImportLoader *l, TmpRec *rec, const char **pp, const char *end)
{
	const char *p = *pp;
	uint64_t root, count, hidden;
	const char *own;
	size_t ol;

	if (!read_num(&p, end, &root) || !read_num(&p, end, &count) || !read_num(&p, end, &hidden) || !read_tok(&p, end, &own, &ol)) return 1;
	rec->root_local = (uint32_t)root;
	rec->declared_count = (uint32_t)count;
	rec->hidden = (int)hidden;
	if (!(ol == 1 && own[0] == '-')) {
		uint16_t dl = 0;
		char *dec = hex_decode(&l->c->arena, own, ol, &dl);

		if (!dec) return 1;
		rec->is_method = 1;
		rec->owner = dec;
		rec->owner_len = dl;
	}
	return 0;
}

static int parse_tpl_file (ImportLoader *l, TmpRec *rec, const char **pp, const char *end)
{
	const char *tok;
	size_t tl;

	if (!read_tok(pp, end, &tok, &tl)) return 0;
	uint16_t fl = 0;
	char *f = hex_decode(&l->c->arena, tok, tl, &fl);

	if (!f) return 1;
	rec->file = f;
	rec->file_len = fl;
	return 0;
}

static int parse_tpl_line (ImportLoader *l, TmpRec *rec, const char **pp, const char *end)
{
	const char *hex;
	size_t hl;
	uint64_t ln;

	if (!read_num(pp, end, &ln) || !read_tok(pp, end, &hex, &hl)) return 1;
	TmpLineRec r = { (uint16_t)ln, hex, (uint16_t)hl };

	tmp_lines_push(rec, &l->c->arena, &r);
	return 0;
}

static int parse_tpl_fx (ImportLoader *l, TmpRec *rec, const char *p, const char *end)
{
	uint64_t node, level, mark;
	const char *tok;
	size_t tlen;

	if (!read_num(&p, end, &node) || !read_num(&p, end, &level)
			|| !read_num(&p, end, &mark) || !read_tok(&p, end, &tok, &tlen))
		return 1;
	TmpFxRec fx = { (uint32_t)node, (uint16_t)level, (uint8_t)mark, NULL, 0 };

	if (!(tlen == 1 && tok[0] == '-')) {
		fx.fn = hex_decode(&l->c->arena, tok, tlen, &fx.fn_len);
		if (!fx.fn) return 1;
	}
	tmp_fx_push(rec, &l->c->arena, &fx);
	return 0;
}

static int parse_tpl_header (ImportLoader *l, uint32_t module_idx, TmpRec *rec, const char *line, size_t len)
{
	const char *p = line;
	const char *end = line + len;
	const char *key;
	size_t klen;

	while (p < end && (*p == ' ' || *p == '\t')) p++;
	p += strlen("// r2i-tpl: ");
	if (!read_tok(&p, end, &key, &klen)) return 0;
	if (klen == 5 && memcmp(key, "begin", 5) == 0) {
		memset(rec, 0, sizeof(*rec));
		rec->root_local = NO_NODE;
		return 0;
	}
	if (klen == 2 && memcmp(key, "id", 2) == 0) {
		const char *mod, *hash;
		size_t ml, hl;
		if (!read_tok(&p, end, &mod, &ml) || !read_tok(&p, end, &hash, &hl)) return 1;
		rec->mod = mod;
		rec->mod_len = (uint16_t)ml;
		rec->hash = hash;
		rec->hash_len = (uint16_t)hl;
		return 0;
	}
	if (klen == 4 && memcmp(key, "decl", 4) == 0) return parse_tpl_decl(l, rec, &p, end);
	if (klen == 4 && memcmp(key, "file", 4) == 0) return parse_tpl_file(l, rec, &p, end);
	if (klen == 4 && memcmp(key, "line", 4) == 0) return parse_tpl_line(l, rec, &p, end);
	if (klen == 4 && memcmp(key, "node", 4) == 0) return parse_tpl_node(&l->c->arena, rec, p, end) ? 0 : 1;
	if (klen == 2 && memcmp(key, "fx", 2) == 0) return parse_tpl_fx(l, rec, p, end);
	if (klen == 3 && memcmp(key, "end", 3) == 0) return finalize_tpl_record(l, module_idx, rec);
	return 0;
}

static char *tok_copy (Arena *a, const char *tok, size_t len)
{
	char *out = arena_alloc(a, len + 1);

	memcpy(out, tok, len);
	out[len] = '\0';
	return out;
}

static int load_inst_line (ImportLoader *l, uint32_t module_idx, const char *line, const char *end, uint32_t use)
{
	Compiler *c = l->c;
	const char *p = line;
	const char *tok;

	while (p < end && (*p == ' ' || *p == '\t')) p++;
	p += strlen("// r2i-inst: ");
	const char *mod, *hash, *link, *hex;
	size_t ml, hl, ll, xl;

	if (!read_tok(&p, end, &mod, &ml) || !read_tok(&p, end, &hash, &hl) || !read_tok(&p, end, &link, &ll) || !read_tok(&p, end, &hex, &xl)) {
		fprintf(stderr, "Error: invalid template instance record\n");
		return 1;
	}
	uint16_t akey_len = 0;
	char *akey = hex_decode(&c->arena, hex, xl, &akey_len);

	if (!akey) return 1;
	char *mcopy = tok_copy(&c->arena, mod, ml);
	char *hcopy = tok_copy(&c->arena, hash, hl);
	char *lcopy = tok_copy(&c->arena, link, ll);
	Sema *s = &c->sema;

	if (!tmpl_find_instance(s, mcopy, hcopy, akey) && s->instance_count >= 256) {
		ImportModule *imod = c->sema.modules + module_idx;

		error_report(&c->err, ERR_ERROR, node_loc(c->parser.ast.nodes + use), "too many template instantiations (max 256) while importing module '%.*s'", (int)imod->name_len, imod->name);
		return 1;
	}
	tmpl_register_import_instance(s, mcopy, hcopy, akey, lcopy);
	(void)tok;
	return 0;
}

int import_load_templates (ImportLoader *l, uint32_t module_idx, const char *src, uint32_t use)
{
	TmpRec rec;
	int active = 0;
	const char *p = src;

	memset(&rec, 0, sizeof(rec));
	rec.root_local = NO_NODE;
	while (*p) {
		const char *end = strchr(p, '\n');
		if (!end) end = p + strlen(p);
		size_t len = (size_t)(end - p);

		if (line_prefix(p, len, "// r2i-tpl: ")) {
			if (parse_tpl_header(l, module_idx, &rec, p, len)) {
				l->failed = 1;
				return 1;
			}
			if (len >= 13 && memmem(p, len, "begin", 5)) active = 1;
			if (len >= 3 && memmem(p, len, "end", 3)) active = 0;
		} else if (line_prefix(p, len, "// r2i-inst: ")) {
			if (load_inst_line(l, module_idx, p, end, use)) {
				l->failed = 1;
				return 1;
			}
		}
		(void)active;
		p = *end ? end + 1 : end;
	}
	return 0;
}
