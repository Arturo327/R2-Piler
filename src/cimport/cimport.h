#ifndef CIMPORT_H
#define CIMPORT_H

#include <stdint.h>

#define CIMP_NO_NS 0xFFFFFFFFu

typedef struct CImportField {
	const char *name;
	uint16_t len;
	uint32_t offset;
} CImportField;

typedef struct CImportLayout {
	uint32_t node;
	uint32_t size;
	uint32_t align;
	uint16_t field_count;
	CImportField *fields;
} CImportLayout;

typedef struct CImportItem {
	uint32_t node;
	const char *name;
	uint16_t len;
} CImportItem;

typedef struct CImportName {
	uint32_t node;
	const char *spell;
	uint16_t len;
} CImportName;

typedef struct CImportKey {
	const char *key;
	uint16_t key_len;
	const char *sig;
	uint16_t sig_len;
	uint32_t node;
	uint16_t type;
} CImportKey;

typedef struct CImportNodeKey {
	uint32_t node;
	const char *sym;
	uint16_t sym_len;
	uint32_t key_idx;
} CImportNodeKey;

typedef struct CImportNamespace {
	const char *name;
	uint16_t name_len;
	const char *header;
	uint16_t header_len;
	const char *path;
	uint8_t system;
	const char *block;
	uint32_t block_len;
	char **defines;
	uint32_t define_count;
	uint32_t define_cap;
	CImportItem *items;
	uint32_t item_count;
	uint32_t item_cap;
	CImportName *names;
	uint32_t name_count;
	uint32_t name_cap;
	uint32_t *nodes;
	uint32_t node_count;
	uint32_t node_cap;
	uint32_t module;
	uint8_t loaded;
} CImportNamespace;

typedef struct CImport {
	char **headers;
	uint16_t header_count;
	uint16_t header_cap;
	uint32_t *nodes;
	uint32_t node_count;
	uint32_t node_cap;
	CImportLayout *layouts;
	uint32_t layout_count;
	uint32_t layout_cap;
	CImportNamespace *namespaces;
	uint32_t ns_count;
	uint32_t ns_cap;
	CImportKey *ckeys;
	uint32_t ckey_count;
	uint32_t ckey_cap;
	CImportNodeKey *node_keys;
	uint32_t node_key_count;
	uint32_t node_key_cap;
	void *lib;
} CImport;

struct Compiler;
struct CompilerOpts;
struct Arena;
struct AST;

uint32_t cimp_ns_find (CImport *ci, const char *name, uint16_t len);
uint32_t cimp_ns_new (CImport *ci, struct Arena *a, const char *name, uint16_t len);
uint32_t cimp_ns_of_node (CImport *ci, uint32_t node);
const char *cimp_ns_spelling (CImport *ci, uint32_t node, uint16_t *len);
uint32_t cimp_key_register (CImport *ci, struct Arena *a, uint32_t node, const char *sym, uint16_t sym_len, const char *key, uint16_t key_len);
int cimp_key_set_sig (CImport *ci, struct Arena *a, uint32_t key_idx, const char *sig, uint16_t sig_len);
CImportKey *cimp_key_for_node (CImport *ci, uint32_t node);
CImportKey *cimp_key_find (CImport *ci, const char *key, uint16_t len);
char *cimp_decl_sig (CImport *ci, struct Arena *a, struct AST *ast, uint32_t node, uint16_t *out_len);

int cimport_run (struct Compiler *c, const struct CompilerOpts *opts);
void cimport_post_sema (struct Compiler *c);

#endif