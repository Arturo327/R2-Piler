#include <string.h>

#include "cimport/internal.h"

#define CIMP_FLOAT (-2)
#define CIMP_DOUBLE (-3)

uint32_t cimp_node (CImpRun *r, NodeType type, const char *str, uint16_t len)
{
	AST *ast = r->ast;

	if (ast->count >= ast->cap) {
		uint32_t old = ast->cap;
		uint32_t cap = old ? old << 1 : 64;

		ast->nodes = arena_realloc(&r->c->ast_arena, ast->nodes,
				sizeof(ASTNode) * old, sizeof(ASTNode) * cap);
		ast->cap = cap;
	}
	uint32_t idx = ast->count++;
	ASTNode *n = ast->nodes + idx;

	memset(n, 0, sizeof(*n));
	n->type = (uint8_t)type;
	n->line = (uint16_t)r->loc.line;
	n->col = (uint16_t)r->loc.col;
	n->child = NO_NODE;
	n->next_bro = NO_NODE;
	n->sym = NO_NODE;
	n->type_node = NO_TYPE_NODE;
	n->data_type = TYPE_ERROR;
	n->str = (char *)str;
	n->len = len;
	return idx;
}

uint32_t cimp_literal (CImpRun *r, uint64_t value, int sign)
{
	uint32_t idx = cimp_node(r, sign ? NODE_LIT_i64 : NODE_LIT_u64, NULL, 0);

	r->ast->nodes[idx].u64 = value;
	r->ast->nodes[idx].data_type = sign ? TYPE_UNTYPED_INT : TYPE_UNTYPED_UINT;
	return idx;
}

static void link_child (CImpRun *r, uint32_t parent, uint32_t *last, uint32_t child)
{
	if (*last == NO_NODE) r->ast->nodes[parent].child = child;
	else r->ast->nodes[*last].next_bro = child;
	*last = child;
}

static int builtin_type (CXType t)
{
	switch (t.kind)
	{
	case CXType_Void: return TYPE_VOID;
	case CXType_Bool: return TYPE_u8;
	case CXType_Char_U: case CXType_UChar: return TYPE_u8;
	case CXType_Char_S: case CXType_SChar: return TYPE_i8;
	case CXType_Char16: return TYPE_u16;
	case CXType_Char32: return TYPE_u32;
	case CXType_UShort: return TYPE_u16;
	case CXType_UInt: return TYPE_u32;
	case CXType_ULong: case CXType_ULongLong: return TYPE_u64;
	case CXType_Short: return TYPE_i16;
	case CXType_Int: return TYPE_i32;
	case CXType_Long: case CXType_LongLong: return TYPE_i64;
	case CXType_WChar: return TYPE_i32;
	case CXType_Float: return CIMP_FLOAT;
	case CXType_Double: return CIMP_DOUBLE;
	default: return -1;
	}
}

static int is_unsupported_kind (CXType t)
{
	switch (t.kind)
	{
	case CXType_Record: case CXType_Enum: case CXType_Typedef:
		return 0;
	case CXType_Elaborated:
		return is_unsupported_kind(clang_Type_getNamedType(t));
	default: {
		int builtin = builtin_type(t);

		if (builtin == CIMP_FLOAT || builtin == CIMP_DOUBLE) return 0;
		return builtin < 0 && t.kind != CXType_Pointer
				&& t.kind != CXType_ConstantArray
				&& t.kind != CXType_IncompleteArray
				&& t.kind != CXType_FunctionProto;
	}
	}
}

static int bad_signature_type (CXType t)
{
	t = clang_getCanonicalType(t);
	if (t.kind == CXType_Record) return 1;
	return is_unsupported_kind(t);
}

int cimp_signature_ok (CXType fn)
{
	CXType res;
	int count;

	if (fn.kind != CXType_FunctionProto) return 0;
	res = clang_getResultType(fn);
	if (res.kind != CXType_Void && bad_signature_type(res)) return 0;
	count = clang_getNumArgTypes(fn);
	for (int i = 0; i < count; i++) {
		CXType arg = clang_getArgType(fn, i);

		if (arg.kind == CXType_ConstantArray || arg.kind == CXType_IncompleteArray)
			arg = clang_getArrayElementType(arg);
		arg = clang_getCanonicalType(arg);
		if (arg.kind == CXType_Void) return 0;
		if (bad_signature_type(arg)) return 0;
	}
	return 1;
}

static TypeId type_named (CImpRun *r, CDecl *d, uint32_t owner, uint16_t *out)
{
	uint16_t len;
	char *name = cimp_ns_name(r, d->name, d->name_len, &len);
	uint32_t node = cimp_node(r, NODE_ID, name, len);

	*out = (uint16_t)(node - owner);
	return TYPE_ERROR;
}

static TypeId type_const (CImpRun *r, CXType t, uint32_t owner, uint16_t *out)
{
	CXType base = clang_getUnqualifiedType(t);
	uint32_t node = cimp_node(r, NODE_TYPE_CONST, NULL, 0);
	uint16_t base_node;
	TypeId id = cimp_type(r, base, node, &base_node);

	if (id == TYPE_ERROR && base_node == NO_TYPE_NODE) return TYPE_ERROR;
	r->ast->nodes[node].data_type = id;
	r->ast->nodes[node].type_node = base_node;
	*out = (uint16_t)(node - owner);
	return TYPE_ERROR;
}

static TypeId type_ptr (CImpRun *r, CXType t, uint32_t owner, uint16_t *out)
{
	CXType base = clang_getPointeeType(t);
	uint32_t node = cimp_node(r, NODE_TYPE_PTR, NULL, 0);
	uint16_t base_node;
	TypeId id = cimp_type(r, base, node, &base_node);

	if (id == TYPE_ERROR && base_node == NO_TYPE_NODE) return TYPE_ERROR;
	r->ast->nodes[node].data_type = id;
	r->ast->nodes[node].type_node = base_node;
	*out = (uint16_t)(node - owner);
	return TYPE_ERROR;
}

static TypeId type_array (CImpRun *r, CXType t, uint32_t owner, uint16_t *out)
{
	CXType elem = clang_getArrayElementType(t);
	long long count = clang_getArraySize(t);

	if (count <= 0 || (uint64_t)count > UINT32_MAX) return TYPE_ERROR;
	uint32_t node = cimp_node(r, NODE_TYPE_ARRAY, NULL, 0);
	uint16_t base_node;
	uint32_t dim = cimp_literal(r, (uint64_t)count, 0);

	r->ast->nodes[node].child = dim;
	TypeId id = cimp_type(r, elem, node, &base_node);
	if (id == TYPE_ERROR && base_node == NO_TYPE_NODE) return TYPE_ERROR;
	r->ast->nodes[node].data_type = id;
	r->ast->nodes[node].type_node = base_node;
	*out = (uint16_t)(node - owner);
	return TYPE_ERROR;
}

static int type_fn_item (CImpRun *r, CXType t, uint32_t fn, uint32_t *last)
{
	uint32_t p = cimp_node(r, NODE_FN_PARAM, NULL, 0);
	uint16_t pnode;
	TypeId id;

	if (t.kind == CXType_ConstantArray || t.kind == CXType_IncompleteArray) {
		uint32_t ptr = cimp_node(r, NODE_TYPE_PTR, NULL, 0);
		uint16_t elem_node;

		id = cimp_type(r, clang_getArrayElementType(t), ptr, &elem_node);
		r->ast->nodes[ptr].data_type = id;
		r->ast->nodes[ptr].type_node = elem_node;
		id = TYPE_ERROR;
		pnode = (uint16_t)(ptr - p);
	} else {
		id = cimp_type(r, t, p, &pnode);
	}
	if (id == TYPE_ERROR && pnode == NO_TYPE_NODE) return 1;
	r->ast->nodes[p].data_type = id;
	r->ast->nodes[p].type_node = pnode;
	link_child(r, fn, last, p);
	return 0;
}

static TypeId type_fn (CImpRun *r, CXType t, uint32_t owner, uint16_t *out)
{
	int count = clang_getNumArgTypes(t);
	CXType res = clang_getResultType(t);
	int has_ret = res.kind != CXType_Void;

	if (!cimp_signature_ok(t) || count < 0 || count > UINT16_MAX) return TYPE_ERROR;
	uint32_t node = cimp_node(r, NODE_TYPE_FN, NULL, 0);
	uint32_t last = NO_NODE;
	r->ast->nodes[node].sym = (uint32_t)count;
	r->ast->nodes[node].u64 = has_ret ? 1 : 0;
	if (clang_isFunctionTypeVariadic(t)) r->ast->nodes[node].flags |= NODE_FLAG_VARARG;

	for (int i = 0; i < count; i++)
		if (type_fn_item(r, clang_getArgType(t, i), node, &last)) return TYPE_ERROR;
	if (has_ret && type_fn_item(r, res, node, &last)) return TYPE_ERROR;
	*out = (uint16_t)(node - owner);
	return TYPE_ERROR;
}

TypeId cimp_type (CImpRun *r, CXType t, uint32_t owner, uint16_t *out)
{
	*out = NO_TYPE_NODE;
	if (clang_isConstQualifiedType(t)) return type_const(r, t, owner, out);
	if (t.kind == CXType_Elaborated)
		return cimp_type(r, clang_Type_getNamedType(t), owner, out);
	if (t.kind == CXType_Typedef) {
		CDecl *d = cimp_decl_from_type(r, t);

		if (d && d->kind == CDECL_TYPEDEF && d->named && !d->quiet && !d->skip)
			return type_named(r, d, owner, out);
		return cimp_type(r, clang_getCanonicalType(t), owner, out);
	}
	int builtin = builtin_type(t);

	if (builtin == TYPE_VOID || (builtin > 0 && builtin < TYPE_COUNT))
		return (TypeId)builtin;
	if (builtin == CIMP_FLOAT) return TYPE_f32;
	if (builtin == CIMP_DOUBLE) return TYPE_f64;
	switch (t.kind)
	{
	case CXType_Pointer: return type_ptr(r, t, owner, out);
	case CXType_ConstantArray: return type_array(r, t, owner, out);
	case CXType_FunctionProto: return type_fn(r, t, owner, out);
	case CXType_Record: case CXType_Enum: {
		CDecl *d = cimp_decl_from_type(r, t);

		if (d && d->named && !d->skip) return type_named(r, d, owner, out);
		return TYPE_ERROR;
	}
	default: return TYPE_ERROR;
	}
}
