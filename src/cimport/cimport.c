#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "cimport/internal.h"
#include "cimport/plugin.h"
#include "mangle/mangle.h"
#include "parser/common.h"
#include "sema/common.h"



char *cimp_ns_name (CImpRun *r, const char *name, uint16_t len, uint16_t *out_len)
{
	MangleName m = { .kind = "c", .mod = r->ns, .a = name, .alen = len };
	char *out = mangle_symbol(r->a, &m);

	*out_len = (uint16_t)strlen(out);
	return out;
}

void cimp_ns_item (CImpRun *r, uint32_t node, const char *name, uint16_t len)
{
	CImportNamespace *ns = r->c->cimport.namespaces + r->ns_index;

	if (ns->item_count >= ns->item_cap) {
		uint32_t old = ns->item_cap;

		ns->item_cap = old ? old << 1 : 16;
		ns->items = arena_realloc(r->a, ns->items,
				sizeof(CImportItem) * old, sizeof(CImportItem) * ns->item_cap);
	}
	ns->items[ns->item_count++] = (CImportItem){
		node, cimp_copy(r->a, name, len), len };
}

void cimp_ns_defines (CImpRun *r, const CompilerOpts *opts)
{
	CImportNamespace *ns = r->c->cimport.namespaces + r->ns_index;

	for (int i = 0; i < opts->c_define_count; i++) {
		if (ns->define_count >= ns->define_cap) {
			uint32_t old = ns->define_cap;

			ns->define_cap = old ? old << 1 : 8;
			ns->defines = arena_realloc(r->a, ns->defines,
					sizeof(char *) * old, sizeof(char *) * ns->define_cap);
		}
		const char *d = opts->c_defines[i];

		ns->defines[ns->define_count++] = cimp_copy(r->a, d, (uint16_t)strlen(d));
	}
}

void cimp_ns_spell (CImpRun *r, uint32_t node, const char *spell, uint16_t len)
{
	CImportNamespace *ns = r->c->cimport.namespaces + r->ns_index;

	if (ns->name_count >= ns->name_cap) {
		uint32_t old = ns->name_cap;

		ns->name_cap = old ? old << 1 : 16;
		ns->names = arena_realloc(r->a, ns->names,
				sizeof(CImportName) * old, sizeof(CImportName) * ns->name_cap);
	}
	ns->names[ns->name_count++] = (CImportName){
		node, cimp_copy(r->a, spell, len), len };
}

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

	if (r->quiet) return;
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

	r->loc = error_string_loc(&r->c->err, (ErrorLoc){ n->line, n->col, n->len });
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

static int ns_ident_ok (const char *s, uint16_t len)
{
	if (!len || lexer_is_keyword(s, len)) return 0;
	for (uint16_t i = 0; i < len; i++) {
		unsigned char c = (unsigned char)s[i];
		int alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');

		if (i == 0) {
			if (!alpha && c != '_') return 0;
		} else if (!alpha && c != '_' && !(c >= '0' && c <= '9')) {
			return 0;
		}
	}
	return 1;
}

static char *header_stem (Arena *a, const char *path, uint16_t len, uint16_t *out_len)
{
	const char *base = path;
	const char *dot = NULL;

	for (uint16_t i = 0; i < len; i++)
		if (path[i] == '/') base = path + i + 1;
	uint16_t blen = (uint16_t)(len - (uint16_t)(base - path));
	for (uint16_t i = 0; i < blen; i++)
		if (base[i] == '.') dot = base + i;
	uint16_t stem = dot && dot != base ? (uint16_t)(dot - base) : blen;
	char *out = arena_alloc(a, (size_t)stem + 1);

	memcpy(out, base, stem);
	out[stem] = '\0';
	*out_len = stem;
	return out;
}

static char *directive_ns (CImpRun *r, uint32_t node, uint16_t *len)
{
	ASTNode *n = r->ast->nodes + node;

	if (n->child != NO_NODE) {
		ASTNode *alias = r->ast->nodes + n->child;

		*len = alias->len;
		return cimp_copy(r->a, alias->str, alias->len);
	}
	char *stem = header_stem(r->a, n->str, n->len, len);

	if (ns_ident_ok(stem, *len)) return stem;
	cimp_error(r, "C header '%.*s' cannot be used as a namespace; add 'as <name>'",
			(int)n->len, n->str);
	return NULL;
}

static void set_ns_header (CImpRun *r, CImportNamespace *space, ASTNode *n)
{
	space->header = cimp_copy(r->a, n->str, n->len);
	space->header_len = n->len;
	const char *path = find_header(r, n->str, n->len);

	space->system = path == NULL;
	if (path) {
		char resolved[PATH_MAX];
		const char *key = realpath(path, resolved) ? resolved : path;

		space->path = cimp_copy(r->a, key, (uint16_t)strlen(key));
	}
}

static int same_defines (CImportNamespace *ns, const CompilerOpts *opts)
{
	if (opts->c_define_count < 0 || ns->define_count != (uint32_t)opts->c_define_count) return 0;
	for (uint32_t i = 0; i < ns->define_count; i++)
		if (strcmp(ns->defines[i], opts->c_defines[i]) != 0) return 0;
	return 1;
}

static int same_header (CImpRun *r, CImportNamespace *old, const char *name, uint16_t len)
{
	const char *path = find_header(r, name, len);
	char resolved[PATH_MAX];

	if (old->system != (path == NULL)) return 0;
	if (!old->path || !path)
		return old->header && old->header_len == len
				&& memcmp(old->header, name, len) == 0;
	const char *key = realpath(path, resolved) ? resolved : path;

	return strcmp(old->path, key) == 0;
}

static int namespace_state (CImpRun *r, const CompilerOpts *opts, uint32_t node, const char *ns)
{
	CImport *ci = &r->c->cimport;
	uint32_t existing = cimp_ns_find(ci, ns, r->ns_len);

	if (existing == CIMP_NO_NS) return 0;
	CImportNamespace *old = ci->namespaces + existing;
	ASTNode *dir = r->ast->nodes + node;

	if (old->loaded && same_defines(old, opts)
			&& same_header(r, old, dir->str, dir->len))
		return 1;
	if (dir->child != NO_NODE)
		cimp_error(r, "C namespace '%.*s' is already declared differently"
				" by an imported module", (int)r->ns_len, ns);
	else
		cimp_error(r, "C namespace '%.*s' is already in use; add 'as <name>'",
				(int)r->ns_len, ns);
	return 2;
}

static char *decl_key (CImpRun *r, CDecl *d, uint16_t *out_len)
{
	CXSourceLocation loc = clang_getCursorLocation(d->cursor);
	CXFile file = NULL;
	unsigned line = 0, col = 0, off = 0;

	clang_getSpellingLocation(loc, &file, &line, &col, &off);
	CXString fs = clang_getFileName(file);
	const char *raw = clang_getCString(fs);
	char resolved[PATH_MAX];
	const char *path = raw && raw[0] ? raw : "<unknown>";
	char canon[PATH_MAX];

	if (raw && raw[0] && realpath(raw, resolved)) path = resolved;
	else {
		snprintf(canon, sizeof(canon), "%s", path);
		path = canon;
	}
	const char *kind = "U";

	if (d->kind == CDECL_ENUM) kind = "E";
	else if (d->kind == CDECL_TYPEDEF) kind = "T";
	else if (clang_getCursorKind(d->cursor) == CXCursor_StructDecl) kind = "S";
	clang_disposeString(fs);
	size_t need = strlen(kind) + strlen(path) + 64 + d->spell_len;
	char *key = arena_alloc(r->a, need);

	int n = snprintf(key, need, "%s:%s:%u:%u:%.*s", kind, path, line, col, (int)d->spell_len, d->spell);
	*out_len = (uint16_t)(n < 0 ? 0 : n);
	return key;
}

static void register_decl_keys (CImpRun *r)
{
	CImport *ci = &r->c->cimport;

	for (uint32_t i = 0; i < r->decl_count; i++) {
		CDecl *d = r->decls + i;

		if (d->skip || d->node == NO_NODE || d->kind == CDECL_FN
				|| d->kind == CDECL_VAR) continue;
		uint16_t klen = 0;
		char *key = decl_key(r, d, &klen);
		ASTNode *an = r->ast->nodes + d->node;

		cimp_key_register(ci, r->a, d->node, an->str, an->len, key, klen);
	}
	for (uint32_t i = 0; i < r->decl_count; i++) {
		CDecl *d = r->decls + i;

		if (d->skip || d->node == NO_NODE || d->kind == CDECL_FN
				|| d->kind == CDECL_VAR) continue;
		CImportKey *k = cimp_key_for_node(ci, d->node);

		if (!k) continue;
		r->loc = d->loc;
		uint16_t slen = 0;
		char *sig = cimp_decl_sig(ci, r->a, r->ast, d->node, &slen);
		uint32_t idx = (uint32_t)(k - ci->ckeys);

		if (!cimp_key_set_sig(ci, r->a, idx, sig, slen))
			cimp_error(r, "C type '%.*s' has a different layout/ABI definition in another import", (int)d->spell_len, d->spell);
	}
}

static int make_directive (CImpRun *r, uint32_t node)
{
	cimp_map_init(&r->usrs, r->a);
	cimp_map_init(&r->ordinary, r->a);
	cimp_map_init(&r->types, r->a);
	process_header(r, node);
	if (!r->failed) {
		cimp_assign_names(r);
		cimp_make_all(r);
		register_decl_keys(r);
	}
	for (uint32_t i = 0; i < r->tu_count; i++)
		clang_disposeTranslationUnit(r->tus[i]);
	if (!r->failed) {
		CImportNamespace *space = r->c->cimport.namespaces + r->ns_index;

		space->module = imports_add_c_namespace(&r->c->sema, r->a,
				space->name, space->name_len, space);
		if (space->module == CIMP_NO_NS)
			cimp_error(r, "C namespace '%.*s' conflicts with a module qualifier",
					(int)space->name_len, space->name);
	}
	return r->failed;
}

static int run_directive (Compiler *c, const CompilerOpts *opts, CXIndex index, uint32_t node)
{
	CImpRun r = {0};

	r.c = c;
	r.opts = opts;
	r.a = &c->arena;
	r.ast = &c->parser.ast;
	r.quiet = (uint8_t)opts->c_quiet;
	r.root_last = root_last_child(r.ast);

	ErrorLoc el = {
		r.ast->nodes[node].line, r.ast->nodes[node].col, r.ast->nodes[node].len
	};
	r.loc = error_string_loc(&c->err, el);
	r.index = index;
	char *ns = directive_ns(&r, node, &r.ns_len);

	if (!ns) return 1;
	int state = namespace_state(&r, opts, node, ns);

	if (state) return state == 2;
	CImport *ci = &c->cimport;

	r.ns_index = cimp_ns_new(ci, r.a, ns, r.ns_len);
	r.ns = ci->namespaces[r.ns_index].name;
	set_ns_header(&r, ci->namespaces + r.ns_index, r.ast->nodes + node);
	cimp_ns_defines(&r, opts);
	return make_directive(&r, node);
}

int cimp_plugin_run (Compiler *c, const CompilerOpts *opts)
{
	uint32_t count = 0;
	uint32_t *nodes = directives(c, &count);

	if (!count) return 0;
	CImpRun probe = {0};

	probe.c = c;
	probe.a = &c->arena;
	probe.opts = opts;
	CXIndex index = clang_createIndex(0, 0);

	if (!index) {
		cimp_error(&probe, "cannot initialize libclang");
		return 1;
	}
	int failed = 0;

	for (uint32_t i = 0; i < count; i++)
		if (run_directive(c, opts, index, nodes[i])) failed = 1;
	clang_disposeIndex(index);
	c->sema.c_headers = c->cimport.headers;
	c->sema.c_header_count = c->cimport.header_count;
	c->sema.cimport = &c->cimport;
	return failed;
}

void cimp_plugin_post_sema (Compiler *c)
{
	if (!c->cimport.node_count) return;
	cimp_verify_layouts(&c->cimport, &c->sema, &c->err);
}
