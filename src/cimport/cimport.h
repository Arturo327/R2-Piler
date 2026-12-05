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
	uint16_t define_count;
	uint16_t define_cap;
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
	void *lib;
} CImport;

struct Compiler;
struct CompilerOpts;
struct Arena;

uint32_t cimp_ns_find (CImport *ci, const char *name, uint16_t len);
uint32_t cimp_ns_new (CImport *ci, struct Arena *a, const char *name, uint16_t len);
uint32_t cimp_ns_of_node (CImport *ci, uint32_t node);
const char *cimp_ns_spelling (CImport *ci, uint32_t node, uint16_t *len);

int cimport_run (struct Compiler *c, const struct CompilerOpts *opts);
void cimport_post_sema (struct Compiler *c);

#endif
