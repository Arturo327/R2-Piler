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
	uint8_t hidden;
} ImportedDecl;

typedef struct Reexport {
	const char *name;
	uint16_t len;
	const char *origin;
	uint16_t origin_len;
} Reexport;

typedef struct AliasReexport {
	const char *name;
	uint16_t len;
	uint32_t module;
} AliasReexport;

typedef struct ImportModule {
	const char *name;
	uint16_t name_len;
	char *path;
	const char *mod;
	uint16_t mod_len;
	char *source;
	const char *alloc_link;
	const char *dealloc_link;
	uint32_t init_node;
	uint32_t destroy_node;
	ImportedDecl *items;
	uint16_t item_count;
	uint16_t item_cap;
	NameIndex item_index;
	Reexport *reexports;
	uint16_t reexport_count;
	Reexport *alias_reexports;
	uint16_t alias_reexport_count;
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
	uint8_t wild;
} ImportBinding;

struct Compiler;
struct CompilerOpts;
struct CImportNamespace;
struct Sema;
struct Arena;

uint32_t imports_add_c_namespace (struct Sema *s, struct Arena *a, const char *name, uint16_t len, struct CImportNamespace *ns);
int imports_load (struct Compiler *c, const struct CompilerOpts *opts);

#endif
