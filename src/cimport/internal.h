#ifndef CIMPORT_INTERNAL_H
#define CIMPORT_INTERNAL_H

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#include <clang-c/Index.h>
#pragma GCC diagnostic pop

#include <stdint.h>

#include "arena/arena.h"
#include "compiler.h"
#include "cimport/cimport.h"
#include "parser/ast.h"

typedef enum {
	CDECL_FN = 0,
	CDECL_VAR,
	CDECL_TYPEDEF,
	CDECL_RECORD,
	CDECL_ENUM
} CDeclKind;

typedef struct CDecl {
	CXCursor cursor;
	CXType type;
	const char *usr;
	const char *spell;
	const char *name;
	uint16_t spell_len;
	uint16_t name_len;
	ErrorLoc loc;
	uint8_t kind;
	uint8_t anonymous;
	uint8_t skip;
	uint8_t quiet;
	uint8_t named;
} CDecl;

typedef struct CStrSlot {
	const char *key;
	uint16_t len;
	uint32_t value;
} CStrSlot;

typedef struct CStrMap {
	CStrSlot *slots;
	uint32_t cap;
	uint32_t used;
} CStrMap;

typedef struct CImpRun {
	Compiler *c;
	const CompilerOpts *opts;
	Arena *a;
	AST *ast;
	ErrorLoc loc;

	const char *ns;
	uint16_t ns_len;
	uint32_t ns_index;
	uint8_t quiet;

	CXIndex index;
	CXTranslationUnit *tus;
	uint32_t tu_count;
	uint32_t tu_cap;

	char **paths;
	uint32_t path_count;
	uint32_t path_cap;

	CDecl *decls;
	uint32_t decl_count;
	uint32_t decl_cap;

	CStrMap usrs;
	CStrMap ordinary;
	CStrMap types;

	uint32_t root_last;
	uint8_t float_bits;
	uint8_t failed;
} CImpRun;

#define CIMP_LAYOUT_FIELDS 0
#define CIMP_LAYOUT_OPAQUE 1
#define CIMP_LAYOUT_SKIP 2

uint32_t cimp_hash (const char *s, uint16_t len);
void cimp_map_init (CStrMap *m, Arena *a);
int cimp_map_get (const CStrMap *m, const char *key, uint16_t len, uint32_t *value);
void cimp_map_put (CStrMap *m, Arena *a, const char *key, uint16_t len, uint32_t value);

char *cimp_ns_name (CImpRun *r, const char *name, uint16_t len, uint16_t *out_len);
void cimp_ns_item (CImpRun *r, uint32_t node, const char *name, uint16_t len);
void cimp_ns_spell (CImpRun *r, uint32_t node, const char *spell, uint16_t len);
void cimp_ns_defines (CImpRun *r, const CompilerOpts *opts);
uint32_t cimp_ns_find (CImport *ci, const char *name, uint16_t len);
uint32_t cimp_ns_new (CImport *ci, Arena *a, const char *name, uint16_t len);

char *cimp_cxstr (Arena *a, CXString s, uint16_t *len);
char *cimp_copy (Arena *a, const char *s, uint16_t len);
int cimp_parse_tu (CImpRun *r, const char *path, uint32_t *tu_index);
int cimp_parse_include (CImpRun *r, const char *name, uint16_t len, uint32_t *tu_index);

void cimp_collect (CImpRun *r, uint32_t tu_index);
void cimp_assign_names (CImpRun *r);
CDecl *cimp_decl_from_type (CImpRun *r, CXType t);

uint32_t cimp_node (CImpRun *r, NodeType type, const char *str, uint16_t len);
uint32_t cimp_literal (CImpRun *r, uint64_t value, int sign);
TypeId cimp_type (CImpRun *r, CXType t, uint32_t owner, uint16_t *type_node);
int cimp_signature_ok (CXType fn);
void cimp_make_all (CImpRun *r);

int cimp_layout_record (CImpRun *r, CDecl *d, int *is_packed);
void cimp_make_opaque (CImpRun *r, uint32_t node, uint32_t size, uint32_t align, int is_union);
CImportLayout *cimp_meta_new (CImport *ci, Arena *a, uint32_t node, uint32_t size, uint32_t align);
void cimp_meta_fields (CImpRun *r, CDecl *d, CImportLayout *layout);
int cimp_verify_layouts (CImport *ci, Sema *sema, ErrorReporter *err);

void cimp_warn (CImpRun *r, const char *fmt, ...);
void cimp_error (CImpRun *r, const char *fmt, ...);

#endif
