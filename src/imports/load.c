#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "imports/internal.h"
#include "sema/common.h"
#include "util/paths.h"

typedef struct TextLine {
	const char *str;
	size_t len;
} TextLine;

typedef struct HeaderScan {
	int version;
	int module;
	int init;
	int destroy;
	int imports;
	int reexports;
	int aliases;
} HeaderScan;

typedef struct ImportRequest {
	const char *name;
	uint16_t len;
	const char *alias;
	uint16_t alias_len;
	const char *path;
	uint32_t use;
	int direct;
} ImportRequest;

typedef struct FolderEntry {
	const char *name;
	uint8_t is_dir;
} FolderEntry;

typedef struct ModName {
	const char *str;
	uint16_t len;
} ModName;

typedef struct FolderLoad {
	ModName canon;
	ModName alias;
	uint32_t use;
	int depth;
} FolderLoad;

#define FOLDER_MAX_DEPTH 32

static uint32_t load_module (ImportLoader *l, const ImportRequest *req);
static uint32_t load_path (ImportLoader *l, const ImportRequest *req);
static void load_folder (ImportLoader *l, const char *path, const FolderLoad *fl);
static char *copy_name (ImportLoader *l, const char *s, uint16_t len);

uint32_t import_find_module (Sema *s, const char *name, uint16_t len)
{
	if (!s->module_index.cap) return NO_MODULE;
	uint32_t hash = import_name_hash(name, len);
	uint32_t at = import_index_start(&s->module_index, hash);

	while (import_index_live(&s->module_index, at)) {
		uint32_t i = import_index_entry(&s->module_index, at);

		if (s->modules[i].name_len == len
				&& memcmp(s->modules[i].name, name, len) == 0) return i;
		at = import_index_next(&s->module_index, at);
	}
	return NO_MODULE;
}

ImportedDecl *import_find_item (ImportModule *m, const char *name, uint16_t len)
{
	if (!m->item_index.cap) return NULL;
	uint32_t hash = import_name_hash(name, len);
	uint32_t at = import_index_start(&m->item_index, hash);

	while (import_index_live(&m->item_index, at)) {
		uint32_t i = import_index_entry(&m->item_index, at);

		if (m->items[i].hidden) continue;
		if (m->items[i].len == len && memcmp(m->items[i].name, name, len) == 0)
			return m->items + i;
		at = import_index_next(&m->item_index, at);
	}
	return NULL;
}

static inline ErrorLoc use_loc (ImportLoader *l, uint32_t node)
{
	ErrorLoc loc = node_loc(l->c->parser.ast.nodes + node);

	return error_string_loc(&l->c->err, loc);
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

static const char **search_dirs (ImportLoader *l, uint32_t *count)
{
	if (!l->dirs) {
		Arena *a = &l->c->arena;
		const CompilerOpts *o = l->opts;
		uint32_t total = 2u + (uint32_t)o->import_path_count;
		const char **dirs = arena_alloc(a, sizeof(char *) * total);
		uint32_t n = 0;

		dirs[n++] = source_dir(a, o->path);
		dirs[n++] = o->r2i_dir ? o->r2i_dir : "modules";
		for (int i = 0; i < o->import_path_count; i++) dirs[n++] = o->import_paths[i];
		l->dirs = dirs;
		l->dir_count = n;
	}
	*count = l->dir_count;
	return l->dirs;
}

static uint32_t path_len (const char *dir, uint16_t rel_len, const char *suffix)
{
	size_t dlen = strlen(dir);
	size_t slen = strlen(suffix);

	return (uint32_t)(dlen + (dlen && dir[dlen - 1] == '/' ? 0 : 1)
			+ rel_len + slen + 1);
}

static char *make_path (ImportLoader *l, const char *dir, const char *rel, uint16_t rel_len, const char *suffix)
{
	uint32_t total = path_len(dir, rel_len, suffix);
	char *out = arena_alloc(&l->c->arena, total);

	snprintf(out, total, "%s%s%.*s%s", dir,
			dir[0] && dir[strlen(dir) - 1] == '/' ? "" : "/", (int)rel_len, rel, suffix);
	return out;
}

static char *scratch_path (ImportLoader *l, const char *dir, const char *rel,
		uint16_t rel_len, const char *suffix)
{
	uint32_t total = path_len(dir, rel_len, suffix);

	if (total > l->path_cap) {
		uint32_t old = l->path_cap;

		while (l->path_cap < total) l->path_cap = l->path_cap ? l->path_cap << 1 : 256;
		l->path_buf = arena_realloc(&l->c->arena, l->path_buf, old, l->path_cap);
	}
	snprintf(l->path_buf, total, "%s%s%.*s%s", dir,
			dir[0] && dir[strlen(dir) - 1] == '/' ? "" : "/", (int)rel_len, rel, suffix);
	return l->path_buf;
}

static int dir_has_r2i (ImportLoader *l, const char *dir, int depth)
{
	if (depth > FOLDER_MAX_DEPTH) return 0;
	DIR *d = opendir(dir);

	if (!d) return 0;
	int found = 0;
	struct dirent *de;

	while ((de = readdir(d)) != NULL && !found) {
		const char *name = de->d_name;
		uint16_t len = (uint16_t)strlen(name);
		struct stat st;
		if (!len || name[0] == '.') continue;
		char *full = scratch_path(l, dir, name, len, "");
		if (stat(full, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			uint16_t flen = (uint16_t)strlen(full);
			char *sub = copy_name(l, full, flen);

			found = dir_has_r2i(l, sub, depth + 1);
		}
		else if (S_ISREG(st.st_mode) && len > 4 && !strcmp(name + len - 4, ".r2i"))
			found = 1;
	}
	closedir(d);
	return found;
}

typedef struct PathFind {
	const char *suffix;
	uint8_t want_dir;
	uint8_t need_r2i;
} PathFind;

static const PathFind FIND_FILE = { ".r2i", 0, 0 };
static const PathFind FIND_DIR = { "", 1, 1 };

static const char *find_in_dirs (ImportLoader *l, const char *name, uint16_t len, const PathFind *how)
{
	uint32_t count;
	const char **dirs = search_dirs(l, &count);

	for (uint32_t i = 0; i < count; i++) {
		struct stat st;
		const char *path = scratch_path(l, dirs[i], name, len, how->suffix);

		if (stat(path, &st) != 0) continue;
		if (how->want_dir && !S_ISDIR(st.st_mode)) continue;
		if (!how->want_dir && !S_ISREG(st.st_mode)) continue;
		char *result = copy_name(l, path, (uint16_t)strlen(path));

		if (how->need_r2i && !dir_has_r2i(l, result, 0)) continue;
		return result;
	}
	return NULL;
}

static const char *find_dir (ImportLoader *l, const char *name, uint16_t len, int *has_r2i)
{
	uint32_t count;
	const char **dirs = search_dirs(l, &count);
	const char *any = NULL;

	for (uint32_t i = 0; i < count; i++) {
		struct stat st;
		const char *path = scratch_path(l, dirs[i], name, len, "");

		if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
		char *result = copy_name(l, path, (uint16_t)strlen(path));

		if (!any) any = result;
		if (dir_has_r2i(l, result, 0)) {
			*has_r2i = 1;
			return result;
		}
	}
	*has_r2i = 0;
	return any;
}

static char *read_bytes (ImportLoader *l, const char *path, long *size)
{
	struct stat st;

	if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
		fprintf(stderr, "Error: '%s' is not a regular file\n", path);
		return NULL;
	}
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "Error: could not read '%s'\n", path);
		return NULL;
	}
	if (fseek(f, 0, SEEK_END) != 0 || (*size = ftell(f)) < 0) {
		fprintf(stderr, "Error: cannot determine the size of '%s'\n", path);
		fclose(f);
		return NULL;
	}
	rewind(f);
	char *src = arena_alloc(&l->c->arena, (size_t)*size + 1);
	if (fread(src, 1, (size_t)*size, f) != (size_t)*size) {
		fprintf(stderr, "Error: could not read '%s'\n", path);
		fclose(f);
		return NULL;
	}
	fclose(f);
	src[*size] = '\0';
	return src;
}

static char *read_module_file (ImportLoader *l, const char *path)
{
	long size;
	char *src = read_bytes(l, path, &size);

	if (!src) return NULL;
	if (memchr(src, '\0', (size_t)size)) {
		fprintf(stderr, "Error: '%s' contains embedded NUL bytes\n", path);
		return NULL;
	}

	size_t lines;
	size_t longest;
	error_source_stats(src, &lines, &longest);
	if (lines > UINT16_MAX || longest >= UINT16_MAX) {
		fprintf(stderr, "Error: '%s' is too large to import\n", path);
		return NULL;
	}
	return src;
}

static int next_line (char **cursor, TextLine *line)
{
	char *start = *cursor;

	if (!*start) return 0;
	char *nl = strchr(start, '\n');
	line->str = start;
	line->len = nl ? (size_t)(nl - start) : strlen(start);
	*cursor = nl ? nl + 1 : start + line->len;
	return 1;
}

static void trim_line (TextLine *line)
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

static int line_value (const TextLine *line, const char *key, const char **val, size_t *len)
{
	size_t klen = strlen(key);

	if (line->len < klen || memcmp(line->str, key, klen) != 0) return 0;
	const char *v = line->str + klen;
	size_t n = line->len - klen;
	while (n && (v[n - 1] == ' ' || v[n - 1] == '\t' || v[n - 1] == '\r')) n--;
	while (n && (*v == ' ' || *v == '\t')) {
		v++;
		n--;
	}
	*val = v;
	*len = n;
	return 1;
}

static int header_error (const char *path, const char *msg)
{
	fprintf(stderr, "Error: invalid .r2i file '%s': %s\n", path, msg);
	return 1;
}

static int parse_deps (ImportLoader *l, const char *path, const char *val, size_t len, R2iHeader *h)
{
	size_t seg = 0;

	if (!len) return 0;
	h->dep_count = 0;
	uint32_t count = 1;
	for (size_t i = 0; i < len; i++)
		if (val[i] == ',') count++;
	h->deps = arena_alloc(&l->c->arena, sizeof(char *) * count);
	h->dep_lens = arena_alloc(&l->c->arena, sizeof(uint16_t) * count);

	while (seg <= len) {
		size_t end = seg;
		while (end < len && val[end] != ',') end++;
		size_t a = seg;
		size_t b = end;

		while (a < b && (val[a] == ' ' || val[a] == '\t')) a++;
		while (b > a && (val[b - 1] == ' ' || val[b - 1] == '\t')) b--;
		if (!valid_module_name(val + a, b - a))
			return header_error(path, "invalid module name in '// imports:'");
		h->deps[h->dep_count] = val + a;
		h->dep_lens[h->dep_count] = (uint16_t)(b - a);
		h->dep_count++;
		if (end == len) break;
		seg = end + 1;
	}
	return 0;
}

static int parse_reexports (ImportLoader *l, const char *path, const char *val,
		size_t len, Reexport **out, uint32_t *count, int aliases)
{
	size_t seg = 0;

	*out = NULL;
	*count = 0;
	if (!len) return 0;
	uint32_t cap = 1;
	for (size_t i = 0; i < len; i++)
		if (val[i] == ',') cap++;
	if (cap > UINT16_MAX)
		return header_error(path, "too many re-exports in header");
	Reexport *arr = arena_alloc(&l->c->arena, sizeof(Reexport) * cap);

	while (seg <= len) {
		size_t end = seg;
		while (end < len && val[end] != ',') end++;
		size_t a = seg;
		size_t b = end;

		while (a < b && (val[a] == ' ' || val[a] == '\t')) a++;
		while (b > a && (val[b - 1] == ' ' || val[b - 1] == '\t')) b--;
		const char *at = memchr(val + a, '@', b - a);

		if (!at || at == val + a || at + 1 == val + b)
			return header_error(path, aliases
					? "invalid '// reexport-aliases:' header"
					: "invalid '// reexports:' header");
		size_t nlen = (size_t)(at - (val + a));
		size_t olen = b - (size_t)(at + 1 - val);
		int ok = aliases ? valid_module_name(val + a, nlen) : 1;

		for (size_t i = 0; !aliases && i < nlen; i++) {
			char ch = val[a + i];

			if (!(ch == '_' || (ch >= 'a' && ch <= 'z')
					|| (ch >= 'A' && ch <= 'Z')
					|| (ch >= '0' && ch <= '9'))) ok = 0;
		}
		if (!ok || nlen > UINT16_MAX || olen > UINT16_MAX
				|| !valid_module_name(at + 1, olen))
			return header_error(path, aliases
					? "invalid '// reexport-aliases:' header"
					: "invalid '// reexports:' header");
		arr[*count] = (Reexport){ val + a, (uint16_t)nlen,
				at + 1, (uint16_t)olen };
		(*count)++;
		if (end == len) break;
		seg = end + 1;
	}
	*out = arr;
	return 0;
}

static int parse_decl_pos (ImportLoader *l, const char *path, const char *val, size_t len, R2iHeader *h)
{
	const char *eq = memchr(val, '=', len);
	if (!eq) return header_error(path, "invalid '// decl-pos:' header");
	size_t nlen = (size_t)(eq - val);
	const char *colon = memchr(eq + 1, ':', len - nlen - 1);
	if (!colon) return header_error(path, "invalid '// decl-pos:' header");
	uint32_t line = 0;
	uint32_t col = 0;

	if (colon == eq + 1 || colon + 1 == val + len)
		return header_error(path, "invalid '// decl-pos:' header");
	for (const char *p = eq + 1; p < colon; p++) {
		if (*p < '0' || *p > '9') return header_error(path, "invalid '// decl-pos:' line");
		if (line > (UINT16_MAX - (uint32_t)(*p - '0')) / 10u)
			return header_error(path, "invalid '// decl-pos:' header");
		line = line * 10u + (uint32_t)(*p - '0');
	}
	for (const char *p = colon + 1; p < val + len; p++) {
		if (*p < '0' || *p > '9') return header_error(path, "invalid '// decl-pos:' column");
		if (col > (UINT16_MAX - (uint32_t)(*p - '0')) / 10u)
			return header_error(path, "invalid '// decl-pos:' header");
		col = col * 10u + (uint32_t)(*p - '0');
	}
	if (!nlen || nlen > UINT16_MAX)
		return header_error(path, "invalid '// decl-pos:' header");

	if (h->pose_count == h->pose_cap) {
		uint32_t cap = h->pose_cap ? h->pose_cap * 2 : 8;
		h->poses = arena_realloc(&l->c->arena, h->poses,
				h->pose_cap * sizeof(DeclPos), cap * sizeof(DeclPos));
		h->pose_cap = cap;
	}
	DeclPos *p = h->poses + h->pose_count++;
	*p = (DeclPos){ val, (uint16_t)nlen, (uint16_t)line, (uint16_t)col };
	return 0;
}

static int header_field_core (const char *path, TextLine *line, R2iHeader *h, HeaderScan *scan)
{
	const char *val;
	size_t len;

	if (line_value(line, "// source:", &val, &len)) {
		h->source = val;
		h->source_len = len;
		return 0;
	}
	if (line_value(line, "// module:", &val, &len)) {
		if (!len) return header_error(path, "empty module id");
		if (len > UINT16_MAX) return header_error(path, "module id is too long");
		h->mod = val;
		h->mod_len = len;
		scan->module = 1;
		return 0;
	}
	if (line_value(line, "// has_dynamic_init:", &val, &len)) {
		if (len != 1 || (val[0] != '0' && val[0] != '1'))
			return header_error(path, "invalid 'has_dynamic_init' value");
		h->has_init = (uint16_t)(val[0] - '0');
		scan->init = 1;
		return 0;
	}
	if (line_value(line, "// has_destroy:", &val, &len)) {
		if (len != 1 || (val[0] != '0' && val[0] != '1'))
			return header_error(path, "invalid 'has_destroy' value");
		h->has_destroy = (uint16_t)(val[0] - '0');
		scan->destroy = 1;
		return 0;
	}
	if (line_value(line, "// allocator:", &val, &len)) {
		if (!len) return header_error(path, "empty allocator symbol");
		h->alloc_link = val;
		h->alloc_link_len = len;
		return 0;
	}
	if (line_value(line, "// deallocator:", &val, &len)) {
		if (!len) return header_error(path, "empty deallocator symbol");
		h->dealloc_link = val;
		h->dealloc_link_len = len;
		return 0;
	}
	return -1;
}

static int header_field (ImportLoader *l, const char *path, TextLine *line, R2iHeader *h, HeaderScan *scan)
{
	const char *val;
	size_t len;
	int handled = header_field_core(path, line, h, scan);

	if (handled >= 0) return handled;
	if (line_value(line, "// decl-pos:", &val, &len))
		return parse_decl_pos(l, path, val, len, h);
	if (line_value(line, "// imports:", &val, &len)) {
		if (scan->imports)
			return header_error(path, "duplicate '// imports:' header");
		scan->imports = 1;
		return parse_deps(l, path, val, len, h);
	}
	if (line_value(line, "// reexports:", &val, &len)) {
		if (scan->reexports)
			return header_error(path, "duplicate '// reexports:' header");
		scan->reexports = 1;
		return parse_reexports(l, path, val, len,
				&h->reexports, &h->reexport_count, 0);
	}
	if (line_value(line, "// reexport-aliases:", &val, &len)) {
		if (scan->aliases)
			return header_error(path,
					"duplicate '// reexport-aliases:' header");
		scan->aliases = 1;
		return parse_reexports(l, path, val, len,
				&h->alias_reexports, &h->alias_reexport_count, 1);
	}
	return 0;
}
static int parse_header (ImportLoader *l, const char *path, char *src, R2iHeader *h)
{
	char *cursor = src;
	TextLine line;
	HeaderScan scan = {0};
	int line_no = 0;

	memset(h, 0, sizeof(*h));
	while (next_line(&cursor, &line)) {
		line_no++;
		trim_line(&line);
		if (line.len && line.str[0] != '/') break;
		if (line_no == 1 && line.len == 9
				&& memcmp(line.str, "// r2i v6", 9) == 0) {
			scan.version = 1;
			continue;
		}
		if (header_field(l, path, &line, h, &scan)) return 1;
	}
	if (!scan.version) return header_error(path, "missing '// r2i v6' header");
	if (!scan.module) return header_error(path, "missing '// module:' header");
	if (!scan.init) return header_error(path, "missing '// has_dynamic_init:' header");
	if (!scan.destroy) return header_error(path, "missing '// has_destroy:' header");
	if ((h->alloc_link == NULL) != (h->dealloc_link == NULL))
		return header_error(path, "allocator and deallocator must be declared together");
	return 0;
}

static int same_source (const char *a, const char *b)
{
	char ra[PATH_MAX];
	char rb[PATH_MAX];

	if (!realpath(a, ra) || !realpath(b, rb)) return 0;
	return strcmp(ra, rb) == 0;
}

static int duplicate_module (Sema *s, const R2iHeader *h)
{
	for (uint32_t i = 0; i < s->module_count; i++) {
		ImportModule *m = s->modules + i;

		if (m->mod_len == h->mod_len
				&& memcmp(m->mod, h->mod, h->mod_len) == 0)
			return 1;
	}
	return 0;
}

static int check_module (ImportLoader *l, const R2iHeader *h, uint32_t use)
{
	char source[PATH_MAX];

	if (h->source && h->source_len < sizeof(source)) {
		memcpy(source, h->source, h->source_len);
		source[h->source_len] = '\0';
		if (same_source(l->opts->path, source)) {
			error_report(&l->c->err, ERR_ERROR, use_loc(l, use),
					"a module cannot import the file being compiled");
			l->failed = 1;
			return 1;
		}
	}
	if (duplicate_module(&l->c->sema, h)) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, use),
				"another imported module uses module id '%.*s'",
				(int)h->mod_len, h->mod);
		l->failed = 1;
		return 1;
	}
	return 0;
}

static uint32_t module_new (Sema *s, const char *name, uint16_t len)
{
	if (s->module_count >= s->module_cap) {
		uint32_t old = s->module_cap;
		s->module_cap = old ? old << 1 : 8;
		s->modules = arena_realloc(s->arena, s->modules,
				sizeof(ImportModule) * old, sizeof(ImportModule) * s->module_cap);
	}
	uint32_t idx = s->module_count++;
	ImportModule *m = &s->modules[idx];

	memset(m, 0, sizeof(*m));
	m->name = name;
	m->name_len = len;
	m->init_node = NO_NODE;
	m->destroy_node = NO_NODE;
	return idx;
}

static int alias_taken (Sema *s, const char *name, uint16_t len)
{
	if (!s->alias_index.cap) return 0;
	uint32_t hash = import_root_hash(name, len, '/');
	uint32_t at = import_index_start(&s->alias_index, hash);

	while (import_index_live(&s->alias_index, at)) {
		ImportAlias *a = &s->aliases[import_index_entry(&s->alias_index, at)];

		if (a->len == len && memcmp(a->name, name, len) == 0) return 1;
		at = import_index_next(&s->alias_index, at);
	}
	return 0;
}

static void add_alias_raw (Sema *s, uint32_t module, const char *name, uint16_t len)
{
	uint32_t hash = import_root_hash(name, len, '/');

	if (s->alias_count >= s->alias_cap) {
		uint32_t old = s->alias_cap;
		s->alias_cap = old ? old << 1 : 8;
		s->aliases = arena_realloc(s->arena, s->aliases,
				sizeof(ImportAlias) * old, sizeof(ImportAlias) * s->alias_cap);
	}
	s->aliases[s->alias_count] = (ImportAlias){ name, len, module };
	import_index_add(&s->alias_index, s->arena, hash, s->alias_count);
	s->alias_count++;
}

uint32_t imports_new_c_module (Sema *s, Arena *a, const char *name, uint16_t len)
{
	char *copy = arena_alloc(a, (size_t)len + 1);

	memcpy(copy, name, len);
	copy[len] = '\0';
	uint32_t idx = module_new(s, copy, len);
	ImportModule *m = s->modules + idx;

	m->mod = copy;
	m->mod_len = len;
	m->direct = 1;
	m->c_namespace = 1;
	return idx;
}

int imports_add_c_alias (Sema *s, uint32_t module, const char *name, uint16_t len)
{
	if (alias_taken(s, name, len)) return 1;
	add_alias_raw(s, module, name, len);
	return 0;
}

uint32_t imports_add_c_namespace (Sema *s, Arena *a, const char *name, uint16_t len, CImportNamespace *ns)
{
	if (alias_taken(s, name, len)) return NO_MODULE;
	uint32_t idx = imports_new_c_module(s, a, name, len);
	ImportModule *m = s->modules + idx;

	for (uint32_t i = 0; i < ns->item_count; i++) {
		ImportedDecl item = { ns->items[i].name, ns->items[i].len, ns->items[i].node, 0, 0, 0 };

		imports_add_item(a, m, item);
	}
	add_alias_raw(s, idx, m->name, len);
	return idx;
}

static int add_alias (ImportLoader *l, uint32_t module,
		const char *name, uint16_t len, uint32_t use)
{
	Sema *s = &l->c->sema;

	uint32_t hash = import_root_hash(name, len, '/');
	uint32_t at = s->alias_index.cap ? import_index_start(&s->alias_index, hash) : 0;

	while (s->alias_index.cap && import_index_live(&s->alias_index, at)) {
		ImportAlias *a = &s->aliases[import_index_entry(&s->alias_index, at)];

		if (a->len == len && memcmp(a->name, name, len) == 0) {
			error_report(&l->c->err, ERR_ERROR, use_loc(l, use),
					"module qualifier '%.*s' is already in use", (int)len, name);
			l->failed = 1;
			return 1;
		}
		at = import_index_next(&s->alias_index, at);
	}
	if (s->alias_count >= s->alias_cap) {
		uint32_t old = s->alias_cap;
		s->alias_cap = old ? old << 1 : 8;
		s->aliases = arena_realloc(s->arena, s->aliases,
				sizeof(ImportAlias) * old, sizeof(ImportAlias) * s->alias_cap);
	}
	s->aliases[s->alias_count] = (ImportAlias){ name, len, module };
	import_index_add(&s->alias_index, s->arena, hash, s->alias_count);
	s->alias_count++;
	return 0;
}

static void record_alias_reexport (Sema *s, const char *name, uint16_t len,
		uint32_t module)
{
	for (uint32_t i = 0; i < s->alias_reexport_count; i++) {
		AliasReexport *e = s->alias_reexports + i;

		if (e->module == module && e->len == len
				&& !memcmp(e->name, name, len))
			return;
	}
	if (s->alias_reexport_count >= s->alias_reexport_cap) {
		uint32_t old = s->alias_reexport_cap;

		s->alias_reexport_cap = old ? old << 1 : 8;
		s->alias_reexports = arena_realloc(s->arena, s->alias_reexports,
				sizeof(AliasReexport) * old,
				sizeof(AliasReexport) * s->alias_reexport_cap);
	}
	s->alias_reexports[s->alias_reexport_count++] =
			(AliasReexport){ name, len, module };
}

static int add_alias_req (ImportLoader *l, uint32_t idx,
		const ImportRequest *req)
{
	if (add_alias(l, idx, req->alias, req->alias_len, req->use)) return 1;
	if (req->direct)
		record_alias_reexport(&l->c->sema, req->alias, req->alias_len, idx);
	return 0;
}

static int add_binding(ImportLoader *l, uint32_t module, const char *name, uint16_t len, ImportedDecl *item, uint32_t use, int wild)
{
	Sema *s = &l->c->sema;

	uint32_t hash = import_name_hash(name, len);
	uint32_t at = s->binding_index.cap ? import_index_start(&s->binding_index, hash) : 0;

	while (s->binding_index.cap && import_index_live(&s->binding_index, at)) {
		ImportBinding *b = s->bindings + import_index_entry(&s->binding_index, at);

		if (b->len == len && memcmp(b->name, name, len) == 0) {
			if (wild && b->wild && b->module != module) {
				at = import_index_next(&s->binding_index, at);
				continue;
			}
			error_report(&l->c->err, ERR_ERROR, use_loc(l, use),
					"imported name '%.*s' is already bound", (int)len, name);
			l->failed = 1;
			return 1;
		}
		at = import_index_next(&s->binding_index, at);
	}
	if (s->binding_count >= s->binding_cap) {
		uint32_t old = s->binding_cap;
		s->binding_cap = old ? old << 1 : 8;
		s->bindings = arena_realloc(s->arena, s->bindings,
				sizeof(ImportBinding) * old, sizeof(ImportBinding) * s->binding_cap);
	}
	s->bindings[s->binding_count] = (ImportBinding){ name, len, item, module, use, (uint8_t)wild };
	import_index_add(&s->binding_index, s->arena, hash, s->binding_count);
	s->binding_count++;
	return 0;
}

static void join_name (ImportLoader *l, const ModName *prefix, const char *seg, uint16_t slen, ModName *out)
{
	uint32_t total = (uint32_t)prefix->len + (prefix->len ? 1u : 0u) + slen;
	uint32_t at = 0;
	char *buf = arena_alloc(&l->c->arena, (size_t)total + 1);

	if (prefix->len) {
		memcpy(buf, prefix->str, prefix->len);
		at = prefix->len;
		buf[at++] = '/';
	}
	memcpy(buf + at, seg, slen);
	buf[total] = '\0';
	out->str = buf;
	out->len = (uint16_t)total;
}

static char *copy_name (ImportLoader *l, const char *s, uint16_t len)
{
	char *out = arena_alloc(&l->c->arena, (size_t)len + 1);

	memcpy(out, s, len);
	out[len] = '\0';
	return out;
}

static int entry_cmp (const void *a, const void *b)
{
	const FolderEntry *x = a;
	const FolderEntry *y = b;

	return strcmp(x->name, y->name);
}

static int entry_kind (ImportLoader *l, const char *dir, const char *name,
		uint16_t len, char **full)
{
	struct stat st;

	*full = scratch_path(l, dir, name, len, "");
	if (stat(*full, &st) != 0) return -1;
	if (S_ISDIR(st.st_mode)) return 1;
	if (S_ISREG(st.st_mode) && len > 4 && !strcmp(name + len - 4, ".r2i"))
		return 0;
	return -1;
}

static FolderEntry *collect_entries (ImportLoader *l, const char *dir, uint32_t use, uint32_t *count)
{
	uint32_t cap = 8;
	uint32_t n = 0;
	FolderEntry *out = arena_alloc(&l->c->arena, sizeof(FolderEntry) * cap);
	DIR *d = opendir(dir);

	if (!d) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, use),
				"cannot read module folder '%s'", dir);
		l->failed = 1;
		return NULL;
	}
	struct dirent *de;

	while ((de = readdir(d)) != NULL) {
		const char *name = de->d_name;
		uint16_t len = (uint16_t)strlen(name);
		char *full;
		int kind;

		if (!len || name[0] == '.') continue;
		kind = entry_kind(l, dir, name, len, &full);
		if (kind < 0) continue;
		if (n >= cap) {
			uint32_t old = cap;

			cap <<= 1;
			out = arena_realloc(&l->c->arena, out, sizeof(FolderEntry) * old,
					sizeof(FolderEntry) * cap);
		}
		out[n].name = copy_name(l, name, len);
		out[n].is_dir = (uint8_t)kind;
		n++;
	}
	closedir(d);
	*count = n;
	return out;
}

static void load_folder (ImportLoader *l, const char *path, const FolderLoad *fl)
{
	if (fl->depth > FOLDER_MAX_DEPTH) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, fl->use),
				"module folder is nested too deeply");
		l->failed = 1;
		return;
	}
	uint32_t count = 0;
	FolderEntry *entries = collect_entries(l, path, fl->use, &count);

	if (!entries) return;
	qsort(entries, count, sizeof(FolderEntry), entry_cmp);
	ModName ap = fl->alias.len ? fl->alias : fl->canon;

	for (uint32_t i = 0; i < count; i++) {
		const char *name = entries[i].name;
		uint16_t nlen = (uint16_t)strlen(name);
		uint16_t stem_len = entries[i].is_dir ? nlen : (uint16_t)(nlen - 4);
		ModName mod = {0};
		ModName alias_mod = {0};
		char *full = make_path(l, path, name, nlen, "");

		join_name(l, &fl->canon, name, stem_len, &mod);
		join_name(l, &ap, name, stem_len, &alias_mod);
		if (entries[i].is_dir) {
			FolderLoad next = { mod, alias_mod, fl->use, fl->depth + 1 };

			load_folder(l, full, &next);
			continue;
		}
		ImportRequest req = { .name = mod.str, .len = mod.len,
				.alias = alias_mod.str, .alias_len = alias_mod.len,
				.path = full, .use = fl->use, .direct = 1 };

		(void)load_module(l, &req);
	}
}

static int load_from_sub (ImportLoader *l, uint32_t idx, uint32_t item)
{
	AST *ast = &l->c->parser.ast;
	ASTNode *n = ast->nodes + idx;
	ASTNode *it = ast->nodes + item;
	uint32_t local = it->child != NO_NODE ? it->child : item;
	ModName sub = {0};
	ModName base = { n->str, n->len };

	join_name(l, &base, it->str, it->len, &sub);
	if (find_in_dirs(l, sub.str, sub.len, &FIND_FILE)
			|| find_in_dirs(l, sub.str, sub.len, &FIND_DIR)) {
		if (find_in_dirs(l, n->str, n->len, &FIND_FILE))
			error_report(&l->c->err, ERR_WARNING, use_loc(l, item), "'%.*s' resolves to submodule '%.*s'; a symbol with that name"
				" exported by module '%.*s' is ignored",
				(int)it->len, it->str, (int)sub.len, sub.str,
				(int)n->len, n->str);
		ImportRequest req = { .name = sub.str, .len = sub.len,
			.alias = ast->nodes[local].str, .alias_len = ast->nodes[local].len,
			.use = item, .direct = 1 };
		(void)load_path(l, &req);
		return 1;
	}
	return 0;
}

static int wildcard_seen (ImportModule *m, uint32_t i)
{
	for (uint32_t j = 0; j < i; j++) {
		if (m->items[j].len == m->items[i].len
				&& !memcmp(m->items[j].name, m->items[i].name,
					m->items[i].len))
			return 1;
	}
	return 0;
}

static int wildcard_is_sub (FolderEntry *entries, uint32_t count,
		const char *name, uint16_t len)
{
	uint32_t i;

	for (i = 0; i < count; i++) {
		uint32_t nlen = (uint32_t)strlen(entries[i].name);
		uint32_t stem = entries[i].is_dir ? nlen : nlen - 4;

		if (stem == len && !memcmp(entries[i].name, name, len)) return 1;
	}
	return 0;
}

static void wildcard_warn_sub (ImportLoader *l, uint32_t idx, uint32_t item,
		const char *name, uint16_t len)
{
	ASTNode *from = l->c->parser.ast.nodes + idx;
	ModName base = { from->str, from->len };
	ModName sub = {0};

	join_name(l, &base, name, len, &sub);
	error_report(&l->c->err, ERR_WARNING, use_loc(l, item),
			"'%.*s' resolves to submodule '%.*s'; a symbol with that name"
			" exported by module '%.*s' is ignored",
			(int)len, name, (int)sub.len, sub.str,
			(int)from->len, from->str);
}

static void bind_wildcard_items (ImportLoader *l, uint32_t idx, uint32_t mod, uint32_t item, FolderEntry *entries, uint32_t count)
{
	ImportModule *m = l->c->sema.modules + mod;

	for (uint32_t i = 0; i < m->item_count; i++) {
		const char *name = m->items[i].name;
		uint16_t len = m->items[i].len;

		if (m->items[i].hidden) continue;
		if (wildcard_seen(m, i)) continue;
		if (wildcard_is_sub(entries, count, name, len)) {
			wildcard_warn_sub(l, idx, item, name, len);
			continue;
		}
		add_binding(l, mod, name, len, m->items + i, item, 1);
	}
	for (uint32_t e = 0; e < m->reexport_count; e++) {
		Reexport *re = m->reexports + e;
		uint32_t origin = import_find_module(&l->c->sema, re->origin, re->origin_len);
		ImportedDecl *od;

		if (origin == NO_MODULE) continue;
		if (wildcard_is_sub(entries, count, re->name, re->len)) {
			wildcard_warn_sub(l, idx, item, re->name, re->len);
			continue;
		}
		od = import_find_item(l->c->sema.modules + origin, re->name, re->len);
		if (od) add_binding(l, origin, re->name, re->len, od, item, 1);
	}
}

static void load_wildcard_subs (ImportLoader *l, uint32_t idx, uint32_t item,
		FolderEntry *entries, uint32_t count)
{
	ASTNode *n = l->c->parser.ast.nodes + idx;
	uint32_t i;

	for (i = 0; i < count; i++) {
		uint32_t nlen = (uint32_t)strlen(entries[i].name);
		uint16_t stem = (uint16_t)(entries[i].is_dir ? nlen : nlen - 4);
		ModName base = { n->str, n->len };
		ModName sub = {0};
		ImportRequest req;

		join_name(l, &base, entries[i].name, stem, &sub);
		req = (ImportRequest){ .name = sub.str, .len = sub.len,
				.alias = entries[i].name, .alias_len = stem,
				.use = item, .direct = 1 };
		(void)load_path(l, &req);
	}
}

static void load_wildcard (ImportLoader *l, uint32_t idx, uint32_t item)
{
	ASTNode *n = l->c->parser.ast.nodes + idx;
	const char *dir = find_in_dirs(l, n->str, n->len, &FIND_DIR);
	int has_file = find_in_dirs(l, n->str, n->len, &FIND_FILE) != NULL;
	FolderEntry *entries = NULL;
	uint32_t count = 0;
	uint32_t mod = NO_MODULE;

	if (dir) {
		entries = collect_entries(l, dir, item, &count);
		if (!entries) return;
		qsort(entries, count, sizeof(FolderEntry), entry_cmp);
	}
	if (has_file) {
		ImportRequest req = { .name = n->str, .len = n->len,
				.use = idx, .direct = 1 };

		mod = load_module(l, &req);
		if (mod != NO_MODULE)
			bind_wildcard_items(l, idx, mod, item, entries, count);
	}
	if (dir && count) load_wildcard_subs(l, idx, item, entries, count);
	if (!has_file && !dir) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, item),
				"module '%.*s' does not export '%.*s'",
				(int)n->len, n->str, 1, "*");
		l->failed = 1;
	}
	if (dir && !count) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, item),
				"module folder '%.*s' contains no .r2i files",
				(int)n->len, n->str);
		l->failed = 1;
	}
}

static void load_from (ImportLoader *l, uint32_t idx)
{
	AST *ast = &l->c->parser.ast;
	ASTNode *n = ast->nodes + idx;
	uint32_t mod = NO_MODULE;
	for (uint32_t item = n->child; item != NO_NODE; item = ast->nodes[item].next_bro) {
		ASTNode *it = ast->nodes + item;
		uint32_t local = it->child != NO_NODE ? it->child : item;
		const char *lname = ast->nodes[local].str;
		uint16_t llen = ast->nodes[local].len;

		if (it->len == 1 && it->str && it->str[0] == '*') {
			load_wildcard(l, idx, item);
			continue;
		}
		if (load_from_sub(l, idx, item)) continue;
		if (mod == NO_MODULE
				&& find_in_dirs(l, n->str, n->len, &FIND_FILE)) {
			ImportRequest req = { .name = n->str, .len = n->len,
					.use = idx, .direct = 1 };
			mod = load_module(l, &req);
			if (mod == NO_MODULE) continue;
		}
		if (mod == NO_MODULE) {
			error_report(&l->c->err, ERR_ERROR, use_loc(l, item), "module '%.*s' does not export '%.*s'",
					(int)n->len, n->str, (int)it->len, it->str);
			l->failed = 1;
			continue;
		}
		ImportedDecl *decl = import_find_item(&l->c->sema.modules[mod], it->str, it->len);
		if (!decl) {
			ImportModule *mm = l->c->sema.modules + mod;
			int found = 0;

			for (uint32_t e = 0; e < mm->reexport_count; e++) {
				Reexport *re = mm->reexports + e;
				uint32_t origin;
				ImportedDecl *od;

				if (re->len != it->len || memcmp(re->name, it->str, it->len))
					continue;
				origin = import_find_module(&l->c->sema,
						re->origin, re->origin_len);
				if (origin == NO_MODULE) continue;
				od = import_find_item(l->c->sema.modules + origin,
						re->name, re->len);
				if (!od) continue;
				add_binding(l, origin, lname, llen, od, item, 1);
				found = 1;
			}
			if (found) continue;
			error_report(&l->c->err, ERR_ERROR, use_loc(l, item), "module '%.*s' does not export '%.*s'",
					(int)n->len, n->str, (int)it->len, it->str);
			l->failed = 1;
			continue;
		}
		add_binding(l, mod, lname, llen, decl, item, 0);
	}
}

static void load_import (ImportLoader *l, uint32_t idx)
{
	ASTNode *n = l->c->parser.ast.nodes + idx;
	const char *alias = n->str;
	uint16_t len = n->len;

	if (n->child != NO_NODE) {
		ASTNode *a = l->c->parser.ast.nodes + n->child;

		alias = a->str;
		len = a->len;
	}
	ImportRequest req = { .name = n->str, .len = n->len, .alias = alias,
			.alias_len = len, .use = idx, .direct = 1 };

	(void)load_path(l, &req);
}

static void load_deps (ImportLoader *l, const R2iHeader *h, uint32_t use)
{
	for (uint32_t i = 0; i < h->dep_count; i++) {
		ImportRequest req = { .name = h->deps[i], .len = h->dep_lens[i],
				.use = use, .direct = 0 };

		(void)load_path(l, &req);
	}
}

static void register_alias_reexports (ImportLoader *l, uint32_t idx,
		const char *prefix, uint16_t plen, uint32_t use)
{
	Sema *s = &l->c->sema;
	ImportModule *m = s->modules + idx;

	for (uint32_t i = 0; i < m->alias_reexport_count; i++) {
		Reexport *e = m->alias_reexports + i;
		uint32_t origin = import_find_module(s, e->origin, e->origin_len);
		ModName base = { prefix, plen };
		ModName synth = {0};
		int exists = 0;

		if (origin == NO_MODULE) continue;
		join_name(l, &base, e->name, e->len, &synth);
		for (uint32_t a = 0; a < s->alias_count; a++) {
			if (s->aliases[a].len == synth.len
					&& !memcmp(s->aliases[a].name, synth.str, synth.len))
				exists = 1;
		}
		if (!exists)
			(void)add_alias(l, origin, synth.str, synth.len, use);
	}
}

static uint32_t reuse_module (ImportLoader *l, uint32_t idx, const ImportRequest *req)
{
	Sema *s = &l->c->sema;

	if (s->modules[idx].loading) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, req->use),
				"import cycle while loading module '%.*s'",
				(int)req->len, req->name);
		l->failed = 1;
		return NO_MODULE;
	}
	s->modules[idx].direct |= (uint8_t)req->direct;
	if (req->alias && add_alias_req(l, idx, req))
		return NO_MODULE;
	if (req->alias)
		register_alias_reexports(l, idx, req->alias, req->alias_len, req->use);
	return idx;
}

static void module_set (ImportLoader *l, uint32_t idx, const ImportRequest *req, const char *path, R2iHeader *h)
{
	ImportModule *m = l->c->sema.modules + idx;

	l->header = h;
	m->path = (char *)path;
	m->mod = copy_name(l, h->mod, (uint16_t)h->mod_len);
	m->mod_len = (uint16_t)h->mod_len;
	if (l->c->codegen.dwarf && h->source)
		m->source = copy_name(l, h->source, (uint16_t)h->source_len);
	m->has_init = (uint8_t)h->has_init;
	m->has_destroy = (uint8_t)h->has_destroy;
	m->reexports = h->reexports;
	m->reexport_count = (uint16_t)h->reexport_count;
	m->alias_reexports = h->alias_reexports;
	m->alias_reexport_count = (uint16_t)h->alias_reexport_count;
	if (h->alloc_link)
		m->alloc_link = copy_name(l, h->alloc_link, (uint16_t)h->alloc_link_len);
	if (h->dealloc_link)
		m->dealloc_link = copy_name(l, h->dealloc_link, (uint16_t)h->dealloc_link_len);
	m->direct = (uint8_t)req->direct;
}

static uint32_t open_module (ImportLoader *l, const ImportRequest *req, char **src, R2iHeader *h)
{
	Sema *s = &l->c->sema;
	const char *path = req->path ? req->path : find_in_dirs(l, req->name, req->len, &FIND_FILE);

	if (!path) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, req->use),
				"cannot find module '%.*s' (.r2i not found in the source"
				" directory, the modules directory or a -p path)",
				(int)req->len, req->name);
		l->failed = 1;
		return NO_MODULE;
	}
	*src = read_module_file(l, path);
	if (!*src) {
		l->failed = 1;
		return NO_MODULE;
	}
	if (imports_load_c_blocks(l, *src, path, req->use)) return NO_MODULE;
	if (parse_header(l, path, *src, h) || check_module(l, h, req->use)) {
		l->failed = 1;
		return NO_MODULE;
	}
	uint32_t idx = module_new(s, req->name, req->len);

	module_set(l, idx, req, path, h);
	if (req->alias && add_alias_req(l, idx, req)) {
		l->c->sema.module_count--;
		l->failed = 1;
		return NO_MODULE;
	}
	import_index_add(&s->module_index, s->arena, import_name_hash(req->name, req->len), idx);
	return idx;
}

static void record_module_order (Sema *s, uint32_t idx)
{
	if (s->module_order_count >= s->module_order_cap) {
		uint32_t old_cap = s->module_order_cap;

		s->module_order_cap = old_cap ? old_cap << 1 : 8;
		s->module_order = arena_realloc(s->arena, s->module_order,
				old_cap * sizeof(uint32_t), s->module_order_cap * sizeof(uint32_t));
	}
	s->module_order[s->module_order_count++] = idx;
}

static uint32_t load_module (ImportLoader *l, const ImportRequest *req)
{
	Sema *s = &l->c->sema;
	uint32_t idx = import_find_module(s, req->name, req->len);
	if (idx != NO_MODULE) return reuse_module(l, idx, req);

	R2iHeader h;
	char *src;
	idx = open_module(l, req, &src, &h);
	if (idx == NO_MODULE) return NO_MODULE;

	s->modules[idx].loading = 1;
	if (import_parse_body(l, idx, src, s->modules[idx].path, req->use)) {
		s->modules[idx].loading = 0;
		return NO_MODULE;
	}
	load_deps(l, &h, req->use);
	record_module_order(s, idx);
	l->header = NULL;
	s->modules[idx].loading = 0;
	if (req->alias)
		register_alias_reexports(l, idx, req->alias, req->alias_len, req->use);
	return idx;
}

static uint32_t load_path (ImportLoader *l, const ImportRequest *req)
{
	int has_r2i;
	const char *dir = find_dir(l, req->name, req->len, &has_r2i);

	if (dir && has_r2i) {
		ModName name = { req->name, req->len };
		ModName alias = { req->alias, req->alias ? req->alias_len : 0 };
		FolderLoad fl = { name, alias, req->use, 0 };

		load_folder(l, dir, &fl);
		return NO_MODULE;
	}
	if (dir) {
		error_report(&l->c->err, ERR_ERROR, use_loc(l, req->use),
				"module folder '%.*s' contains no .r2i files",
				(int)req->len, req->name);
		l->failed = 1;
		return NO_MODULE;
	}
	ImportRequest file = *req;

	file.path = NULL;
	return load_module(l, &file);
}

static uint32_t *collect_import_nodes (Compiler *c, uint32_t *count)
{
	AST *ast = &c->parser.ast;
	uint32_t cap = 8;
	uint32_t n = 0;
	uint32_t *out = arena_alloc(&c->arena, sizeof(uint32_t) * cap);

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		uint8_t type = ast->nodes[idx].type;

		if (type == NODE_IMPORT_DEC && ast->nodes[idx].op) continue;
		if (type != NODE_IMPORT_DEC && type != NODE_FROM_DEC) continue;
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

int imports_load (Compiler *c, const CompilerOpts *opts)
{
	ImportLoader l = { .c = c, .opts = opts, .failed = 0 };
	uint32_t count = 0;
	uint32_t *nodes = collect_import_nodes(c, &count);

	for (uint32_t i = 0; i < count; i++) {
		ASTNode *n = &c->parser.ast.nodes[nodes[i]];

		if (n->type == NODE_IMPORT_DEC) load_import(&l, nodes[i]);
		else if (n->type == NODE_FROM_DEC) load_from(&l, nodes[i]);
	}
	return l.failed;
}
