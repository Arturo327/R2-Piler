#ifndef CIMPORT_H
#define CIMPORT_H

#include <stdint.h>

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
	void *lib;
} CImport;

struct Compiler;
struct CompilerOpts;

int cimport_run (struct Compiler *c, const struct CompilerOpts *opts);
void cimport_post_sema (struct Compiler *c);

#endif
