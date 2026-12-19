#include <stdio.h>
#include <string.h>

#include "cimport/cimport.h"
#include "imports/internal.h"
#include "sema/common.h"

typedef struct CNameMeta {
	const char *sym;
	uint16_t sym_len;
	const char *spell;
	uint16_t spell_len;
} CNameMeta;

typedef struct CBlock {
	ImportLoader *l;
	CImportNamespace *ns;
	const char *path;
	uint32_t use;
	char *start;
	char *code;
	char *code_end;
	char *end;
	char *ns_name;
	uint16_t ns_len;
	char *header;
	uint16_t header_len;
	char *cpath;
	char **defines;
	uint32_t define_count;
	uint32_t define_cap;
	CNameMeta *names;
	uint32_t name_count;
	uint32_t name_cap;
	uint8_t system;
} CBlock;

typedef struct Line {
	char *str;
	uint32_t len;
	char *next;
} Line;

static int line_next (char *cursor, Line *line)
{
	if (!*cursor) return 0;
	char *nl = strchr(cursor, '\n');
	line->str = cursor;
	line->len = nl ? (uint32_t)(nl - cursor) : (uint32_t)strlen(cursor);
	line->next = nl ? nl + 1 : cursor + line->len;
	return 1;
}

static void line_trim (Line *line)
{
	while (line->len && (line->str[line->len - 1] == ' '
			|| line->str[line->len - 1] == '\t'
			|| line->str[line->len - 1] == '\r'))
		line->len--;
	while (line->len && (*line->str == ' ' || *line->str == '\t')) {
		line->str++;
		line->len--;
	}
}

static int line_key (const Line *line, const char *key, const char **val, uint32_t *len)
{
	size_t klen = strlen(key);

	if (line->len < klen || memcmp(line->str, key, klen) != 0) return 0;
	const char *v = line->str + klen;
	uint32_t n = line->len - (uint32_t)klen;

	while (n && (*v == ' ' || *v == '\t')) { v++; n--; }
	while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
	if (!n) return 0;
	*val = v;
	*len = n;
	return 1;
}

static char *block_copy (ImportLoader *l, const char *s, uint32_t len)
{
	char *out = arena_alloc(&l->c->arena, (size_t)len + 1);

	memcpy(out, s, len);
	out[len] = '\0';
	return out;
}

static void block_push_define (CBlock *b, const char *v, uint32_t len)
{
	if (b->define_count >= b->define_cap) {
		uint32_t old = b->define_cap;
		b->define_cap = old ? old << 1 : 8;
		b->defines = arena_realloc(&b->l->c->arena, b->defines,
				sizeof(char *) * old, sizeof(char *) * b->define_cap);
	}
	b->defines[b->define_count++] = block_copy(b->l, v, len);
}

static void block_push_name (CBlock *b, const char *v, uint32_t len)
{
	const char *eq = strstr(v, " = ");
	uint32_t sym_len = eq ? (uint32_t)(eq - v) : 0;

	if (!eq || !sym_len || eq + 3 >= v + len) return;
	if (b->name_count >= b->name_cap) {
		uint32_t old = b->name_cap;
		b->name_cap = old ? old << 1 : 16;
		b->names = arena_realloc(&b->l->c->arena, b->names,
				sizeof(CNameMeta) * old, sizeof(CNameMeta) * b->name_cap);
	}
	const char *spell = eq + 3;
	uint32_t spell_len = len - sym_len - 3;

	b->names[b->name_count++] = (CNameMeta){
		block_copy(b->l, v, sym_len), (uint16_t)sym_len,
		block_copy(b->l, spell, spell_len), (uint16_t)spell_len };
}

static void block_include (CBlock *b, const char *v, uint32_t len)
{
	if (len < 2) return;
	if (v[0] == '<' && v[len - 1] == '>') b->system = 1;
	else if (v[0] != '"' || v[len - 1] != '"') return;
	b->header = block_copy(b->l, v + 1, len - 2);
	b->header_len = (uint16_t)(len - 2);
}

static int block_meta (CBlock *b, const Line *line)
{
	const char *v;
	uint32_t len;

	if (line_key(line, "// c-include:", &v, &len)) {
		block_include(b, v, len);
		return 1;
	}
	if (line_key(line, "// c-path:", &v, &len)) {
		b->cpath = block_copy(b->l, v, len);
		return 1;
	}
	if (line_key(line, "// c-define:", &v, &len)) {
		block_push_define(b, v, len);
		return 1;
	}
	if (line_key(line, "// c-name:", &v, &len)) {
		block_push_name(b, v, len);
		return 1;
	}
	return 0;
}

static void ns_push_node (CImportNamespace *ns, Arena *a, uint32_t node)
{
	if (ns->node_count >= ns->node_cap) {
		uint32_t old = ns->node_cap;

		ns->node_cap = old ? old << 1 : 16;
		ns->nodes = arena_realloc(a, ns->nodes,
				sizeof(uint32_t) * old, sizeof(uint32_t) * ns->node_cap);
	}
	ns->nodes[ns->node_count++] = node;
}

static void block_collect_names (CBlock *b, ImportModule *m)
{
	AST *ast = &b->l->c->parser.ast;

	for (uint16_t i = 0; i < m->item_count; i++) {
		ASTNode *n = ast->nodes + m->items[i].node;

		ns_push_node(b->ns, &b->l->c->arena, m->items[i].node);
		for (uint32_t k = 0; k < b->name_count; k++) {
			CNameMeta *meta = b->names + k;

			if (meta->sym_len != n->len || memcmp(meta->sym, n->str, n->len) != 0)
				continue;
			if (b->ns->name_count >= b->ns->name_cap) {
				uint32_t old = b->ns->name_cap;
				b->ns->name_cap = old ? old << 1 : 16;
				b->ns->names = arena_realloc(&b->l->c->arena, b->ns->names,
						sizeof(CImportName) * old, sizeof(CImportName) * b->ns->name_cap);
			}
			b->ns->names[b->ns->name_count++] = (CImportName){
				m->items[i].node, meta->spell, meta->spell_len };
			break;
		}
	}
}

static void block_store_meta (CBlock *b)
{
	b->ns->header = b->header;
	b->ns->header_len = b->header_len;
	b->ns->path = b->cpath;
	b->ns->system = b->system;
	b->ns->defines = b->defines;
	b->ns->define_count = b->define_count;
	b->ns->block = block_copy(b->l, b->start, (uint32_t)(b->end - b->start));
	b->ns->block_len = (uint32_t)(b->end - b->start);
	b->ns->loaded = 1;
}

static int block_finish (CBlock *b)
{
	CImport *ci = &b->l->c->cimport;
	uint32_t existing = cimp_ns_find(ci, b->ns_name, b->ns_len);

	if (existing != CIMP_NO_NS) {
		CImportNamespace *ns = ci->namespaces + existing;
		uint32_t len = (uint32_t)(b->end - b->start);

		if (ns->block && ns->block_len == len
				&& memcmp(ns->block, b->start, len) == 0) return 0;
		ErrorLoc loc = error_string_loc(&b->l->c->err, node_loc(b->l->c->parser.ast.nodes + b->use));

		error_report(&b->l->c->err, ERR_ERROR, loc,
				"C namespace '%.*s' is declared differently by another imported module",
				(int)b->ns_len, b->ns_name);
		b->l->failed = 1;
		return 1;
	}
	uint32_t idx = cimp_ns_new(ci, &b->l->c->arena, b->ns_name, b->ns_len);

	b->ns = ci->namespaces + idx;
	uint32_t module = imports_new_c_module(&b->l->c->sema, &b->l->c->arena,
			b->ns_name, b->ns_len);
	if (module == NO_MODULE || imports_add_c_alias(&b->l->c->sema, module, b->ns_name, b->ns_len)) {
		ErrorLoc loc = error_string_loc(&b->l->c->err, node_loc(b->l->c->parser.ast.nodes + b->use));

		error_report(&b->l->c->err, ERR_ERROR, loc,
				"C namespace '%.*s' conflicts with a module qualifier",
				(int)b->ns_len, b->ns_name);
		b->l->failed = 1;
		return 1;
	}
	b->ns->module = module;
	char *code = block_copy(b->l, b->code, (uint32_t)(b->code_end - b->code));

	if (import_parse_c_block(b->l, module, code, b->path, b->use)) return 1;
	block_store_meta(b);
	block_collect_names(b, b->l->c->sema.modules + module);
	return 0;
}

static void block_begin (CBlock *b, ImportLoader *l, const char *path, uint32_t use, Line *line)
{
	char *start = line->str;
	const char *v;
	uint32_t len;

	line_trim(line);
	line_key(line, "// c-namespace:", &v, &len);
	memset(b, 0, sizeof(*b));
	b->start = start;
	b->l = l;
	b->path = path;
	b->use = use;
	b->ns_name = block_copy(l, v, len);
	b->ns_len = (uint16_t)len;
}

static int block_end (CBlock *b, Line *line, int *in_block)
{
	if (!b->code) b->code = line->str;
	if (!b->code_end) b->code_end = line->str;
	b->end = line->next;
	if (block_finish(b)) return 1;
	for (char *p = b->start; p < b->end; p++)
		if (*p != '\n' && *p != '\r') *p = ' ';
	*in_block = 0;
	return 0;
}

int imports_load_c_blocks (ImportLoader *l, char *src, const char *path, uint32_t use)
{
	CBlock b = {0};
	Line line;
	char *cursor = src;
	int in_block = 0;

	while (line_next(cursor, &line)) {
		cursor = line.next;
		Line t = line;

		line_trim(&t);
		if (!in_block) {
			if (t.len > 15 && memcmp(t.str, "// c-namespace:", 15) == 0) {
				block_begin(&b, l, path, use, &line);
				in_block = 1;
			}
			continue;
		}
		if (t.len == 8 && memcmp(t.str, "// c-end", 8) == 0) {
			if (block_end(&b, &line, &in_block)) return 1;
			continue;
		}
		if (block_meta(&b, &t)) continue;
		if (!b.code) b.code = line.str;
		b.code_end = line.next;
	}
	if (in_block) {
		fprintf(stderr, "Error: invalid .r2i file '%s': unterminated C namespace\n", path);
		l->failed = 1;
		return 1;
	}
	return l->failed;
}
