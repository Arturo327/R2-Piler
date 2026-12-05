#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "cimport/internal.h"
#include "cimport/plugin.h"
#include "parser/common.h"
#include "sema/common.h"

static char *format_msg (CImpRun *r, const char *fmt, va_list ap)
{
	va_list copy;
	int n;

	va_copy(copy, ap);
	n = vsnprintf(NULL, 0, fmt, copy);
	va_end(copy);
	char *buf = arena_alloc(r->a, (size_t)n + 1);

	vsnprintf(buf, (size_t)n + 1, fmt, ap);
	return buf;
}

void cimp_warn (CImpRun *r, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	char *msg = format_msg(r, fmt, ap);

	va_end(ap);
	error_report(&r->c->err, ERR_WARNING, r->loc, "%s", msg);
}

void cimp_error (CImpRun *r, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	char *msg = format_msg(r, fmt, ap);

	va_end(ap);
	error_report(&r->c->err, ERR_ERROR, r->loc, "%s", msg);
	r->failed = 1;
}

static char *source_dir (Arena *a, const char *path)
{
	const char *slash = strrchr(path, '/');

	if (!slash) return ".";
	size_t len = (size_t)(slash - path);

	if (!len) return "/";
	char *dir = arena_alloc(a, len + 1);

	memcpy(dir, path, len);
	dir[len] = '\0';
	return dir;
}

static const char *try_file (Arena *a, const char *dir, const char *name, uint16_t len)
{
	size_t dlen = strlen(dir);
	size_t total = (dir[0] ? dlen + 1 : 0) + len + 1;
	char *path = arena_alloc(a, total);

	if (dir[0]) snprintf(path, total, "%s/%.*s", dir, (int)len, name);
	else snprintf(path, total, "%.*s", (int)len, name);
	struct stat st;

	if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return NULL;
	return path;
}

static const char *find_header (CImpRun *r, const char *name, uint16_t len)
{
	const char *hit = try_file(r->a, "", name, len);

	if (hit) return hit;
	const CompilerOpts *o = r->opts;
	const char *dir = source_dir(r->a, o->path);

	hit = try_file(r->a, dir, name, len);
	if (hit) return hit;
	for (int i = 0; i < o->c_include_count; i++) {
		hit = try_file(r->a, o->c_include_paths[i], name, len);
		if (hit) return hit;
	}
	return NULL;
}

static void push_path (CImpRun *r, const char *key)
{
	if (r->path_count >= r->path_cap) {
		uint32_t old = r->path_cap;

		r->path_cap = old ? old << 1 : 4;
		r->paths = arena_realloc(r->a, r->paths, sizeof(char *) * old,
				sizeof(char *) * r->path_cap);
	}
	r->paths[r->path_count++] = cimp_copy(r->a, key, (uint16_t)strlen(key));
}

static int seen_path (CImpRun *r, const char *path)
{
	char real[PATH_MAX];
	const char *key = realpath(path, real) ? real : path;

	for (uint32_t i = 0; i < r->path_count; i++)
		if (strcmp(r->paths[i], key) == 0) return 1;
	push_path(r, key);
	return 0;
}

static void add_header (CImpRun *r, const char *name, uint16_t len)
{
	CImport *ci = &r->c->cimport;

	if (ci->header_count >= ci->header_cap) {
		uint16_t old = ci->header_cap;
		uint16_t cap = old >= 0x4000 ? 0xFFFF : (uint16_t)(old ? old << 1 : 8);

		ci->headers = arena_realloc(r->a, ci->headers, sizeof(char *) * old,
				sizeof(char *) * cap);
		ci->header_cap = cap;
	}
	ci->headers[ci->header_count++] = cimp_copy(r->a, name, len);
}

static void process_header (CImpRun *r, uint32_t node)
{
	ASTNode *n = r->ast->nodes + node;

	r->loc = (ErrorLoc){ n->line, n->col, n->len };
	const char *path = find_header(r, n->str, n->len);

	if (!path) {
		char key[PATH_MAX];
		uint32_t tu;

		snprintf(key, sizeof(key), "<%.*s>", (int)n->len, n->str);
		if (seen_path(r, key)) return;
		add_header(r, n->str, n->len);
		if (cimp_parse_include(r, n->str, n->len, &tu)) return;
		cimp_collect(r, tu);
		return;
	}
	uint32_t tu;

	if (seen_path(r, path)) return;
	add_header(r, n->str, n->len);
	if (cimp_parse_tu(r, path, &tu)) return;
	cimp_collect(r, tu);
}

static uint32_t *directives (Compiler *c, uint32_t *count)
{
	AST *ast = &c->parser.ast;
	uint32_t cap = 8;
	uint32_t n = 0;
	uint32_t *out = arena_alloc(&c->arena, sizeof(uint32_t) * cap);

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		if (ast->nodes[idx].type != NODE_IMPORT_DEC
				|| ast->nodes[idx].op != IMPORT_LANG_C) continue;
		if (n >= cap) {
			uint32_t old = cap;

			cap <<= 1;
			out = arena_realloc(&c->arena, out, sizeof(uint32_t) * old,
					sizeof(uint32_t) * cap);
		}
		out[n++] = idx;
	}
	*count = n;
	return out;
}

int cimp_plugin_run (Compiler *c, const CompilerOpts *opts)
{
	uint32_t count = 0;
	uint32_t *nodes = directives(c, &count);

	if (!count) return 0;
	CImpRun r = {0};

	r.c = c;
	r.opts = opts;
	r.a = &c->arena;
	r.ast = &c->parser.ast;
	r.root_last = root_last_child(r.ast);
	cimp_map_init(&r.usrs, r.a);
	cimp_map_init(&r.ordinary, r.a);
	cimp_map_init(&r.types, r.a);
	r.index = clang_createIndex(0, 0);
	if (!r.index) {
		cimp_error(&r, "cannot initialize libclang");
		return 1;
	}
	for (uint32_t i = 0; i < count; i++) process_header(&r, nodes[i]);
	if (!r.failed) {
		cimp_assign_names(&r);
		cimp_make_all(&r);
	}
	for (uint32_t i = 0; i < r.tu_count; i++)
		clang_disposeTranslationUnit(r.tus[i]);
	clang_disposeIndex(r.index);
	c->sema.c_headers = c->cimport.headers;
	c->sema.c_header_count = c->cimport.header_count;
	return r.failed;
}

static int is_c_node (CImport *ci, uint32_t node)
{
	for (uint32_t i = 0; i < ci->node_count; i++)
		if (ci->nodes[i] == node) return 1;
	return 0;
}

static int type_has_c (CImport *ci, TypeId id)
{
	if (id == TYPE_ERROR || id < TYPE_COUNT) return 0;
	if (is_c_node(ci, types[id].decl)) return 1;
	switch (type_kind(id))
	{
	case TK_PTR: case TK_ARRAY: case TK_SLICE:
	case TK_ALIAS: case TK_NEWTYPE:
		return type_has_c(ci, types[id].base);
	case TK_FN:
		for (uint16_t i = 0; i < types[id].param_count; i++)
			if (type_has_c(ci, types[id].params[i])) return 1;
		for (uint16_t i = 0; i < types[id].ret_count; i++)
			if (type_has_c(ci, types[id].rets[i])) return 1;
		return 0;
	default:
		return 0;
	}
}

static int fields_expose_c (CImport *ci, Sema *s, uint32_t first)
{
	for (uint32_t m = first; m != NO_NODE; m = s->ast->nodes[m].next_bro) {
		ASTNode *n = s->ast->nodes + m;

		if (n->type == NODE_FIELD_DEC && type_has_c(ci, n->data_type)) return 1;
		if ((n->type == NODE_STRUCT_DEC || n->type == NODE_CLASS_DEC)
				&& fields_expose_c(ci, s, n->child)) return 1;
	}
	return 0;
}

static int sig_exposes_c (CImport *ci, Sema *s, uint32_t fn)
{
	ASTNode *n = s->ast->nodes + fn;
	uint32_t args = n->child;
	uint32_t ret = s->ast->nodes[args].next_bro;

	for (uint32_t p = s->ast->nodes[args].child; p != NO_NODE;
			p = s->ast->nodes[p].next_bro)
		if (type_has_c(ci, s->ast->nodes[p].data_type)) return 1;
	if (type_has_c(ci, s->ast->nodes[ret].data_type)) return 1;
	for (uint32_t item = s->ast->nodes[ret].child; item != NO_NODE;
			item = s->ast->nodes[item].next_bro)
		if (type_has_c(ci, s->ast->nodes[item].data_type)) return 1;
	return 0;
}

static int decl_exposes_c (CImport *ci, Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	switch (n->type)
	{
	case NODE_VAR_DEC: case NODE_ARR_DEC: case NODE_EXTERN_VAR_DEC:
	case NODE_TYPE_DEC: case NODE_NEWTYPE_DEC:
		return type_has_c(ci, n->data_type);
	case NODE_FN_DEC: case NODE_EXTERN_FN_DEC:
		return sig_exposes_c(ci, s, idx);
	case NODE_STRUCT_DEC: case NODE_CLASS_DEC:
		return fields_expose_c(ci, s, n->child);
	default:
		return 0;
	}
}

void cimp_plugin_post_sema (Compiler *c)
{
	CImport *ci = &c->cimport;
	AST *ast = &c->parser.ast;

	if (!ci->node_count) return;
	cimp_verify_layouts(ci, &c->sema, &c->err);
	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (!(n->flags & (NODE_FLAG_PUB | NODE_FLAG_EXPORT))) continue;
		if (is_c_node(ci, idx) || !decl_exposes_c(ci, &c->sema, idx)) continue;
		if (n->str)
			error_report(&c->err, ERR_ERROR, node_loc(n),
					"declaration '%.*s' is public but exposes a C-imported type;"
					" this module cannot be imported", (int)n->len, n->str);
		else
			error_report(&c->err, ERR_ERROR, node_loc(n),
					"public declaration exposes a C-imported type;"
					" this module cannot be imported");
	}
}
