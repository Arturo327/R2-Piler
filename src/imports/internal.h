#ifndef IMPORTS_INTERNAL_H
#define IMPORTS_INTERNAL_H

#include <stddef.h>

#include "compiler.h"
#include "imports/imports.h"

#define NO_MODULE 0xFFFFFFFFu

uint32_t import_name_hash (const char *name, uint16_t len);
uint32_t import_root_hash (const char *name, uint16_t len, char sep);
void import_index_add (NameIndex *ix, Arena *a, uint32_t hash, uint32_t idx);
uint32_t import_index_start (const NameIndex *ix, uint32_t hash);
uint32_t import_index_next (const NameIndex *ix, uint32_t at);
uint32_t import_index_entry (const NameIndex *ix, uint32_t at);
int import_index_live (const NameIndex *ix, uint32_t at);

typedef struct DeclPos {
	const char *name;
	uint16_t len;
	uint16_t line;
	uint16_t col;
} DeclPos;

typedef struct R2iHeader {
	const char *source;
	size_t source_len;
	const char *mod;
	size_t mod_len;
	const char *alloc_link;
	size_t alloc_link_len;
	const char *dealloc_link;
	size_t dealloc_link_len;
	uint16_t has_init;
	uint16_t has_destroy;
	const char **deps;
	uint16_t *dep_lens;
	uint32_t dep_count;
	Reexport *reexports;
	uint32_t reexport_count;
	Reexport *alias_reexports;
	uint32_t alias_reexport_count;
	DeclPos *poses;
	uint32_t pose_count;
	uint32_t pose_cap;
} R2iHeader;

typedef struct HiddenName {
	const char *source;
	uint16_t slen;
	const char *target;
	uint16_t tlen;
} HiddenName;

typedef struct ImportLoader {
	Compiler *c;
	const CompilerOpts *opts;
	R2iHeader *header;
	int failed;
	const char **dirs;
	uint32_t dir_count;
	char *path_buf;
	uint32_t path_cap;
	HiddenName *hidden;
	uint32_t hidden_count;
	uint32_t hidden_cap;
} ImportLoader;

uint32_t import_find_module (Sema *s, const char *name, uint16_t len);
ImportedDecl *import_find_item (ImportModule *m, const char *name, uint16_t len);
int imports_reexport_module (Sema *s, ImportModule *m, const char *name, uint16_t len, uint32_t *origin);
void imports_add_item (Arena *a, ImportModule *m, ImportedDecl item);
uint32_t imports_new_c_module (Sema *s, Arena *a, const char *name, uint16_t len);
int imports_add_c_alias (Sema *s, uint32_t module, const char *name, uint16_t len);
int imports_load_c_blocks (ImportLoader *l, char *src, const char *path, uint32_t use);
int import_parse_c_block (ImportLoader *l, uint32_t module_idx, char *src, const char *path, uint32_t use);
int import_parse_body (ImportLoader *l, uint32_t module_idx, char *src, const char *path, uint32_t use);
int import_prepare_hidden (ImportLoader *l, const char *src);
int import_load_templates (ImportLoader *l, uint32_t module_idx, const char *src, uint32_t use);

#endif
