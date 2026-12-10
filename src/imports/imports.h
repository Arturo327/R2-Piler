#ifndef IMPORTS_H
#define IMPORTS_H

#include <stdint.h>

typedef struct IndexEntry IndexEntry;

typedef struct NameIndex {
	IndexEntry *entries;
	uint32_t cap;
	uint32_t used;
} NameIndex;

typedef struct ImportedDecl {
	const char *name;
	uint16_t len;
	uint32_t node;
	uint16_t line;
	uint16_t col;
} ImportedDecl;

#define IFACE_RET_MAX 4

typedef struct IfaceFxParam {
	const char *name;
	uint16_t len;
	uint8_t effect;
} IfaceFxParam;

typedef struct IfaceFx {
	uint32_t node;
	uint32_t line;
	IfaceFxParam *params;
	uint16_t param_count;
	uint8_t ret[IFACE_RET_MAX];
	uint8_t ret_count;
	uint8_t has_vararg;
	uint8_t vararg;
	uint8_t unknown;
} IfaceFx;

typedef struct ImportModule {
	const char *name;
	uint16_t name_len;
	char *path;
	const char *mod;
	uint16_t mod_len;
	char *source;
	uint32_t init_node;
	uint32_t destroy_node;
	ImportedDecl *items;
	uint16_t item_count;
	uint16_t item_cap;
	NameIndex item_index;
	uint8_t has_init;
	uint8_t has_destroy;
	uint8_t direct;
	uint8_t loading;
	uint8_t c_namespace;
} ImportModule;

typedef struct ImportAlias {
	const char *name;
	uint16_t len;
	uint32_t module;
} ImportAlias;

typedef struct ImportBinding {
	const char *name;
	uint16_t len;
	ImportedDecl *item;
	uint32_t module;
	uint32_t node;
} ImportBinding;

struct Compiler;
struct CompilerOpts;
struct CImportNamespace;
struct Sema;
struct Arena;

uint32_t imports_add_c_namespace (struct Sema *s, struct Arena *a, const char *name, uint16_t len, struct CImportNamespace *ns);
int imports_load (struct Compiler *c, const struct CompilerOpts *opts);

#endif
