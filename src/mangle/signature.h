#ifndef MANGLE_SIGNATURE_H
#define MANGLE_SIGNATURE_H

#include <stdint.h>

#include "arena/arena.h"
#include "parser/ast.h"

typedef struct MangleMethod {
	const char *link;
	uint32_t fn_idx;
	TypeId owner;
	int is_public;
} MangleMethod;

char *fn_signature_suffix (Arena *arena, AST *ast, const char *mod, uint32_t fn_idx);
char *type_args_key (Arena *arena, AST *ast, const char *mod,
		const TypeId *args, uint16_t count);
char *mangle_with_signature (Arena *arena, const char *base, const char *sig);
int fn_name_shared (AST *ast, uint32_t scope_head, uint32_t fn_idx, int method);
char *method_symbol_name (Arena *arena, AST *ast, const char *mod, const MangleMethod *m);
char *class_special_symbol (Arena *arena, AST *ast, const char *mod,
		TypeId owner, uint32_t fn_idx, const char *link);

#endif
