#include "parser/common.h"
#include "parser/operators.h"

#include <stdio.h>
#include <string.h>

static const char *node_names[NODE_COUNT] = {
	[NODE_ERROR] = "NODE_ERROR",
	[NODE_EMPTY] = "NODE_EMPTY",
	[NODE_ASSIGN] = "NODE_ASSIGN",
	[NODE_ADD_ASSIGN] = "NODE_ADD_ASSIGN",
	[NODE_SUB_ASSIGN] = "NODE_SUB_ASSIGN",
	[NODE_MUL_ASSIGN] = "NODE_MUL_ASSIGN",
	[NODE_DIV_ASSIGN] = "NODE_DIV_ASSIGN",
	[NODE_MOD_ASSIGN] = "NODE_MOD_ASSIGN",
	[NODE_AND_A_ASSIGN] = "NODE_AND_A_ASSIGN",
	[NODE_OR_A_ASSIGN] = "NODE_OR_A_ASSIGN",
	[NODE_XOR_ASSIGN] = "NODE_XOR_ASSIGN",
	[NODE_LS_ASSIGN] = "NODE_LS_ASSIGN",
	[NODE_RS_ASSIGN] = "NODE_RS_ASSIGN",
	[NODE_INC] = "NODE_INC",
	[NODE_DEC] = "NODE_DEC",
	[NODE_EQ] = "NODE_EQ",
	[NODE_NE] = "NODE_NE",
	[NODE_CLASS_EQ] = "NODE_CLASS_EQ",
	[NODE_GT] = "NODE_GT",
	[NODE_GE] = "NODE_GE",
	[NODE_LT] = "NODE_LT",
	[NODE_LE] = "NODE_LE",
	[NODE_AND_L] = "NODE_AND_L",
	[NODE_OR_L] = "NODE_OR_L",
	[NODE_NOT_L] = "NODE_NOT_L",
	[NODE_LIT_CHAR] = "NODE_LIT_CHAR",
	[NODE_LIT_STR] = "NODE_LIT_STR",
	[NODE_LIT_i64] = "NODE_LIT_i64",
	[NODE_LIT_u64] = "NODE_LIT_u64",
	[NODE_LIT_FLOAT] = "NODE_LIT_FLOAT",
	[NODE_ADD] = "NODE_ADD",
	[NODE_SUB] = "NODE_SUB",
	[NODE_MUL] = "NODE_MUL",
	[NODE_DIV] = "NODE_DIV",
	[NODE_MOD] = "NODE_MOD",
	[NODE_AND_A] = "NODE_AND_A",
	[NODE_OR_A] = "NODE_OR_A",
	[NODE_XOR] = "NODE_XOR",
	[NODE_RS] = "NODE_RS",
	[NODE_LS] = "NODE_LS",
	[NODE_NOT_A] = "NODE_NOT_A",
	[NODE_NEG] = "NODE_NEG",
	[NODE_CAST] = "NODE_CAST",
	[NODE_TERNARY] = "NODE_TERNARY",
	[NODE_IF] = "NODE_IF",
	[NODE_ELIF] = "NODE_ELIF",
	[NODE_ELSE] = "NODE_ELSE",
	[NODE_WHILE] = "NODE_WHILE",
	[NODE_DO_WHILE] = "NODE_DO_WHILE",
	[NODE_FOR] = "NODE_FOR",
	[NODE_BREAK] = "NODE_BREAK",
	[NODE_CONTINUE] = "NODE_CONTINUE",
	[NODE_SWITCH] = "NODE_SWITCH",
	[NODE_CASE] = "NODE_CASE",
	[NODE_DEFAULT] = "NODE_DEFAULT",
	[NODE_FN_DEC] = "NODE_FN_DEC",
	[NODE_ARGS_DEC] = "NODE_ARGS_DEC",
	[NODE_RET_DEC] = "NODE_RET_DEC",
	[NODE_RET] = "NODE_RET",
	[NODE_FN_CALL] = "NODE_FN_CALL",
	[NODE_VAR_DEC] = "NODE_VAR_DEC",
	[NODE_ID] = "NODE_ID",
	[NODE_BLOCK] = "NODE_BLOCK",
	[NODE_ROOT] = "NODE_ROOT",
	[NODE_ENUM_DEC] = "NODE_ENUM_DEC",
	[NODE_ENUM_VAL] = "NODE_ENUM_VAL",
	[NODE_DOT] = "NODE_DOT",
	[NODE_TYPE_REF] = "NODE_TYPE_REF",
	[NODE_TYPE_CONCRETE] = "NODE_TYPE_CONCRETE",
	[NODE_TYPE_DEC] = "NODE_TYPE_DEC",
	[NODE_NEWTYPE_DEC] = "NODE_NEWTYPE_DEC",
	[NODE_EXTERN_FN_DEC] = "NODE_EXTERN_FN_DEC",
	[NODE_EXTERN_VAR_DEC] = "NODE_EXTERN_VAR_DEC",
	[NODE_DEREF] = "NODE_DEREF",
	[NODE_ADDR] = "NODE_ADDR",
	[NODE_SIZEOF] = "NODE_SIZEOF",
	[NODE_LIT_NULL] = "NODE_LIT_NULL",
	[NODE_TYPE_PTR] = "NODE_TYPE_PTR",
	[NODE_TYPE_CONST] = "NODE_TYPE_CONST",
	[NODE_INDEX] = "NODE_INDEX",
	[NODE_ARR_DEC] = "NODE_ARR_DEC",
	[NODE_ARRAY_INIT] = "NODE_ARRAY_INIT",
	[NODE_TYPE_ARRAY] = "NODE_TYPE_ARRAY",
	[NODE_TYPE_SLICE] = "NODE_TYPE_SLICE",
	[NODE_STRUCT_DEC] = "NODE_STRUCT_DEC",
	[NODE_CLASS_DEC] = "NODE_CLASS_DEC",
	[NODE_FIELD_DEC] = "NODE_FIELD_DEC",
	[NODE_STRUCT_INIT] = "NODE_STRUCT_INIT",
	[NODE_FIELD_INIT] = "NODE_FIELD_INIT",
	[NODE_INDEX_INIT] = "NODE_INDEX_INIT",
	[NODE_RET_ITEM] = "NODE_RET_ITEM",
	[NODE_MULTI_ASSIGN] = "NODE_MULTI_ASSIGN",
	[NODE_ALIGNOF] = "NODE_ALIGNOF",
	[NODE_OFFSETOF] = "NODE_OFFSETOF",
	[NODE_NAMED_ARG] = "NODE_NAMED_ARG",
	[NODE_SPREAD] = "NODE_SPREAD",
	[NODE_MODULE_DEC] = "NODE_MODULE_DEC",
	[NODE_DEPENDS_DEC] = "NODE_DEPENDS_DEC",
	[NODE_TYPE_FN] = "NODE_TYPE_FN",
	[NODE_FN_PARAM] = "NODE_FN_PARAM",
	[NODE_IMPORT_DEC] = "NODE_IMPORT_DEC",
	[NODE_FROM_DEC] = "NODE_FROM_DEC",
	[NODE_NEW] = "NODE_NEW",
	[NODE_NEW_CTOR] = "NODE_NEW_CTOR",
	[NODE_DELETE] = "NODE_DELETE",
	[NODE_CTOR_CALL] = "NODE_CTOR_CALL",
	[NODE_DROP] = "NODE_DROP",
	[NODE_RESET] = "NODE_RESET",
	[NODE_DEFER] = "NODE_DEFER",
	[NODE_ALLOCATOR_DEC] = "NODE_ALLOCATOR_DEC",
	[NODE_DEALLOCATOR_DEC] = "NODE_DEALLOCATOR_DEC",
	[NODE_TMPL_PARAM] = "NODE_TMPL_PARAM",
	[NODE_TMPL_CONS] = "NODE_TMPL_CONS",
	[NODE_TMPL_ARG] = "NODE_TMPL_ARG",
	[NODE_TMPL_CTOR] = "NODE_TMPL_CTOR",
};

static void dump_decl_flags (ASTNode *n)
{
	if (n->str && !(n->flags & NODE_FLAG_INDIRECT))
		printf(" name=\"%.*s\"", (int)n->len, n->str);
	if (n->op != OP_NONE) printf(" op=%s", op_canon(n->op));
	if (n->tmpl != NO_TMPL) printf(" tmpl=%u", n->tmpl);
	if (n->flags & NODE_FLAG_STATIC) printf(" static");
	if (n->flags & NODE_FLAG_PUB) {
		if (n->flags & NODE_FLAG_EXPORT) printf(" export");
		else printf(" pub");
	}
	if (!(n->flags & NODE_FLAG_PUB) && (n->flags & NODE_FLAG_REF))
		printf(" ref");
	if (n->flags & NODE_FLAG_UNION) printf(" union");
	if (n->flags & NODE_FLAG_PACKED) printf(" packed");
	if (n->flags & NODE_FLAG_PRIV) printf(" priv");
	if (n->virt) printf(" virtual");
	if (n->flags & NODE_FLAG_SELF) printf(" self");
	if (n->flags & NODE_FLAG_METHOD) printf(" method");
	if (n->flags & NODE_FLAG_INIT) printf(" init");
	if (n->flags & NODE_FLAG_DESTROY) printf(" destroy");
	if (n->flags & NODE_FLAG_BITFIELD) {
		printf(" bitfield=%u", n->sym);
		if (n->flags & NODE_FLAG_BITFIELD_TYPED) printf(" typed");
	}
}

static void dump_literal_value (ASTNode *n)
{
	switch (n->type)
	{
	case NODE_LIT_i64: printf(" i64=%llu", (unsigned long long)n->u64); break;
	case NODE_LIT_u64: printf(" u64=%llu", (unsigned long long)n->u64); break;
	case NODE_LIT_FLOAT: {
		double value;

		memcpy(&value, &n->u64, sizeof(value));
		printf(" f64=%.17g", value);
		break;
	}
	case NODE_LIT_CHAR:
		printf(" char='");
		print_escaped(&n->chr, 1, '\'');
		printf("'");
		break;
	case NODE_LIT_STR: case NODE_ID:
		printf(" str=\"");
		print_escaped(n->str, n->len, '"');
		printf("\"");
		break;
	case NODE_BREAK: case NODE_CONTINUE:
		printf(" level=%llu", (unsigned long long)n->u64);
		break;
	default: break;
	}
}

static void dump_misc_value (ASTNode *n)
{
	switch (n->type)
	{
	case NODE_DOT: case NODE_FIELD_INIT: case NODE_NAMED_ARG:
		printf(" field=\"%.*s\"", (int)n->len, n->str);
		break;
	case NODE_INDEX_INIT: printf(" indices=%u", n->sym); break;
	case NODE_ARGS_DEC:
		if (n->flags & NODE_FLAG_VARARG_TYPED) printf(" typed variadic");
		else if (n->flags & NODE_FLAG_VARARG) printf(" variadic");
		break;
	case NODE_CAST:
		if (n->flags & NODE_FLAG_LITERAL) printf(" literal");
		break;
	case NODE_NEW:
		printf(" dims=%llu", (unsigned long long)n->u64);
		if (n->flags & NODE_FLAG_CUSTOM_ALLOC) printf(" custom-alloc");
		break;
	case NODE_NEW_CTOR:
		if (n->flags & NODE_FLAG_CUSTOM_ALLOC) printf(" custom-alloc");
		break;
	case NODE_DELETE:
		if (n->flags & NODE_FLAG_CUSTOM_ALLOC) printf(" custom-free");
		break;
	default: break;
	}
}

static void dump_node_value (ASTNode *n)
{
	switch (n->type)
	{
	case NODE_LIT_i64: case NODE_LIT_u64: case NODE_LIT_CHAR: case NODE_LIT_FLOAT:
	case NODE_LIT_STR: case NODE_ID: case NODE_BREAK: case NODE_CONTINUE:
		dump_literal_value(n);
		break;
	case NODE_DOT: case NODE_FIELD_INIT: case NODE_NAMED_ARG:
	case NODE_INDEX_INIT: case NODE_ARGS_DEC: case NODE_CAST:
	case NODE_NEW: case NODE_NEW_CTOR: case NODE_DELETE:
		dump_misc_value(n);
		break;
	case NODE_VAR_DEC: case NODE_ARR_DEC: case NODE_FN_DEC: case NODE_FN_CALL:
	case NODE_ENUM_DEC: case NODE_ENUM_VAL:
	case NODE_TYPE_DEC: case NODE_NEWTYPE_DEC:
	case NODE_EXTERN_FN_DEC: case NODE_EXTERN_VAR_DEC:
	case NODE_STRUCT_DEC: case NODE_CLASS_DEC: case NODE_FIELD_DEC:
	case NODE_MODULE_DEC:
	case NODE_DEPENDS_DEC: case NODE_RET_DEC: case NODE_RET_ITEM:
	case NODE_IMPORT_DEC: case NODE_FROM_DEC:
	case NODE_ALLOCATOR_DEC: case NODE_DEALLOCATOR_DEC:
		dump_decl_flags(n);
		break;
	default:
		break;
	}
}

static void dump_dim (AST *ast, uint32_t idx)
{
	if (idx == NO_NODE) {
		printf("?");
		return;
	}

	ASTNode *n = &ast->nodes[idx];

	switch (n->type)
	{
	case NODE_LIT_i64: printf("%lld", (long long)n->i64); break;
	case NODE_LIT_u64: printf("%llu", (unsigned long long)n->u64); break;
	case NODE_LIT_CHAR: printf("%d", (int)n->chr); break;
	default: printf("?"); break;
	}
}

static void dump_type_name (AST *ast, ASTNode *n);

static void dump_array_name (AST *ast, ASTNode *n)
{
	ASTNode *p = n;

	while (p->type_node != NO_TYPE_NODE) {
		ASTNode *next = &ast->nodes[(uint32_t)(p - ast->nodes) + p->type_node];

		if (next->type != NODE_TYPE_ARRAY && next->type != NODE_TYPE_SLICE) {
			dump_type_name(ast, next);
			break;
		}
		p = next;
	}
	if (p->type_node == NO_TYPE_NODE) printf("%s", types[p->data_type].name);

	for (ASTNode *q = n; ; ) {
		if (q->type == NODE_TYPE_SLICE) printf("[]");
		else {
			printf("[");
			dump_dim(ast, q->child);
			printf("]");
		}
		if (q == p) return;
		q = &ast->nodes[(uint32_t)(q - ast->nodes) + q->type_node];
	}
}

static void dump_fn_type (AST *ast, ASTNode *n)
{
	ASTNode *item = n->child != NO_NODE ? &ast->nodes[n->child] : NULL;

	printf("fn(");
	for (uint32_t i = 0; i < n->sym && item; i++) {
		if (i) printf(", ");
		dump_type_name(ast, item->type_node != NO_TYPE_NODE
				? &ast->nodes[(uint32_t)(item - ast->nodes) + item->type_node]
				: item);
		item = item->next_bro != NO_NODE ? &ast->nodes[item->next_bro] : NULL;
	}
	if (n->flags & NODE_FLAG_VARARG) printf("%s...", n->sym ? ", " : "");
	printf(")");
	if (!n->u64) return;
	printf(n->u64 == 1 ? " : " : " : (");
	for (uint32_t i = 0; i < n->u64 && item; i++) {
		if (i) printf(", ");
		dump_type_name(ast, item->type_node != NO_TYPE_NODE
				? &ast->nodes[(uint32_t)(item - ast->nodes) + item->type_node]
				: item);
		item = item->next_bro != NO_NODE ? &ast->nodes[item->next_bro] : NULL;
	}
	if (n->u64 > 1) printf(")");
}

static void dump_type_name (AST *ast, ASTNode *n)
{
	if (n->type == NODE_TYPE_PTR) {
		printf("ptr ");
		if (n->type_node != NO_TYPE_NODE) {
			uint32_t idx = (uint32_t)(n - ast->nodes) + n->type_node;
			dump_type_name(ast, &ast->nodes[idx]);
		} else {
			printf("%s", types[n->data_type].name);
		}
		return;
	}
	if (n->type == NODE_TYPE_CONST) {
		printf("const ");
		if (n->type_node != NO_TYPE_NODE) {
			uint32_t idx = (uint32_t)(n - ast->nodes) + n->type_node;
			dump_type_name(ast, &ast->nodes[idx]);
		} else {
			printf("%s", types[n->data_type].name);
		}
		return;
	}
	if (n->type == NODE_TYPE_ARRAY || n->type == NODE_TYPE_SLICE) {
		dump_array_name(ast, n);
		return;
	}
	if (n->type == NODE_TYPE_FN) {
		dump_fn_type(ast, n);
		return;
	}
	if (n->type == NODE_TYPE_CONCRETE) {
		printf("%s", types[n->data_type].name);
		return;
	}
	if (n->type == NODE_TYPE_REF) {
		printf("%.*s", (int)n->len, n->str);
		return;
	}
	printf("%s", types[n->data_type].name);
}

static void dump_type (AST *ast, ASTNode *n)
{
	if (n->type_node != NO_TYPE_NODE) {
		uint32_t idx = (uint32_t)(n - ast->nodes) + n->type_node;
		printf(" type=");
		dump_type_name(ast, &ast->nodes[idx]);
		return;
	}
	if ((n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC)
			&& n->data_type == TYPE_VOID) {
		printf(" untyped");
		return;
	}
	printf(" type=%s", types[n->data_type].name);
}

static int dump_shows_type (ASTNode *n)
{
	if (n->type == NODE_FIELD_DEC && (n->flags & NODE_FLAG_BITFIELD)
			&& !(n->flags & NODE_FLAG_BITFIELD_TYPED))
		return 0;

	return n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC
			|| n->type == NODE_EXTERN_VAR_DEC || n->type == NODE_RET_DEC
			|| n->type == NODE_CAST || n->type == NODE_ENUM_DEC || n->type == NODE_TYPE_DEC
			|| n->type == NODE_NEWTYPE_DEC || n->type == NODE_FIELD_DEC
			|| n->type == NODE_RET_ITEM
			|| (n->type == NODE_SIZEOF && n->child == NO_NODE)
			|| (n->type == NODE_ALIGNOF && n->child == NO_NODE)
			|| n->type == NODE_OFFSETOF;
}

static void dump_node (AST *ast, uint32_t idx, int depth)
{
	while (idx != NO_NODE) {
		ASTNode *n = &ast->nodes[idx];
		uint32_t child = n->child;
		uint32_t next = n->next_bro;
		const char *name = n->type < NODE_COUNT ? node_names[n->type] : "UNKNOWN";

		for (int k = 0; k < depth; k++) printf("  ");
		printf("%s [%u:%u]", name, n->line, n->col);

		dump_node_value(n);

		if (dump_shows_type(n))
			dump_type(ast, n);
		if (n->type == NODE_CLASS_DEC && n->type_node != NO_TYPE_NODE) {
			printf(" base=");
			dump_type_name(ast, &ast->nodes[idx + n->type_node]);
		}

		printf("\n");
		if (n->type == NODE_FN_CALL && (n->flags & NODE_FLAG_INDIRECT))
			dump_node(ast, (uint32_t)n->u64, depth + 1);
		if (n->type == NODE_RESET || n->type == NODE_DEFER)
			dump_node(ast, (uint32_t)n->u64, depth + 1);
		dump_node(ast, child, depth + 1);
		if (n->type == NODE_INDEX_INIT || (n->type == NODE_NEW_CTOR
				&& (n->flags & NODE_FLAG_CUSTOM_ALLOC)))
			dump_node(ast, (uint32_t)n->u64, depth + 1);
		idx = next;
	}
}

void dump_ast (AST *ast)
{
	if (ast->count == 0)
		return;
	dump_node(ast, 0, 0);
}
