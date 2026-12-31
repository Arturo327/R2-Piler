#include <stdio.h>
#include <string.h>

#include "cimport/internal.h"

typedef struct FieldEmit {
	CImpRun *r;
	uint32_t record;
	uint32_t last;
	int failed;
} FieldEmit;

typedef struct EnumEmit {
	CImpRun *r;
	uint32_t node;
	uint32_t last;
	int bad;
	int sign;
} EnumEmit;

static int make_record_named (CImpRun *r, CXCursor cur, const char *name, uint16_t len);
static int make_enum_named (CImpRun *r, CXCursor cur, const char *name, uint16_t len);
static enum CXChildVisitResult visit_field_decl (CXCursor cur, CXCursor parent, CXClientData data);

static void record_node (CImport *ci, Arena *a, uint32_t node)
{
	if (ci->node_count >= ci->node_cap) {
		uint32_t old = ci->node_cap;

		ci->node_cap = old ? old << 1 : 32;
		ci->nodes = arena_realloc(a, ci->nodes, sizeof(uint32_t) * old, sizeof(uint32_t) * ci->node_cap);
	}
	ci->nodes[ci->node_count++] = node;
}

static void record_space (CImportNamespace *ns, Arena *a, uint32_t node)
{
	if (ns->node_count >= ns->node_cap) {
		uint32_t old = ns->node_cap;

		ns->node_cap = old ? old << 1 : 32;
		ns->nodes = arena_realloc(a, ns->nodes,
				sizeof(uint32_t) * old, sizeof(uint32_t) * ns->node_cap);
	}
	ns->nodes[ns->node_count++] = node;
}

static char *cursor_spell (CImpRun *r, CXCursor cur, const char *fallback, uint16_t fb_len, uint16_t *len)
{
	CXString s = clang_getTypeSpelling(clang_getCursorType(cur));
	const char *text = clang_getCString(s);
	char *out;

	if (text && text[0] && !strchr(text, '(')) {
		*len = (uint16_t)strlen(text);
		out = cimp_copy(r->a, text, *len);
	} else {
		*len = fb_len;
		out = cimp_copy(r->a, fallback, fb_len);
	}
	clang_disposeString(s);
	return out;
}

static void mark_spell (CImpRun *r, uint32_t node, CXCursor cur, const char *fallback, uint16_t fb_len)
{
	uint16_t len;
	char *spell = cursor_spell(r, cur, fallback, fb_len, &len);

	cimp_ns_spell(r, node, spell, len);
}

static uint32_t make_top (CImpRun *r, NodeType type, const char *name, uint16_t len, uint16_t flags)
{
	uint16_t ast_len;
	char *ast = cimp_ns_name(r, name, len, &ast_len);
	uint32_t node = cimp_node(r, type, ast, ast_len);

	r->ast->nodes[node].flags = (uint16_t)(NODE_FLAG_PUB | NODE_FLAG_C_IMPORT
			| NODE_FLAG_IMPORTED | flags);
	record_node(&r->c->cimport, r->a, node);
	record_space(r->c->cimport.namespaces + r->ns_index, r->a, node);
	if (len) cimp_ns_item(r, node, name, len);
	return node;
}

static void link_top (CImpRun *r, uint32_t node)
{
	if (r->root_last == NO_NODE) r->ast->nodes[0].child = node;
	else r->ast->nodes[r->root_last].next_bro = node;
	r->root_last = node;
}

static uint32_t add_child (CImpRun *r, uint32_t parent, uint32_t last, uint32_t child)
{
	if (last == NO_NODE) r->ast->nodes[parent].child = child;
	else r->ast->nodes[last].next_bro = child;
	return child;
}

static int build_type (CImpRun *r, CXType t, uint32_t owner, TypeId *id, uint16_t *node)
{
	*id = cimp_type(r, t, owner, node);
	if (*id == TYPE_ERROR && *node == NO_TYPE_NODE) return 1;
	return 0;
}

static int build_param (CImpRun *r, CXType t, uint32_t owner, TypeId *id, uint16_t *node)
{
	if (t.kind == CXType_ConstantArray || t.kind == CXType_IncompleteArray) {
		uint32_t ptr = cimp_node(r, NODE_TYPE_PTR, NULL, 0);
		uint16_t base;
		TypeId elem = cimp_type(r, clang_getArrayElementType(t), ptr, &base);

		if (elem == TYPE_ERROR && base == NO_TYPE_NODE) return 1;
		r->ast->nodes[ptr].data_type = elem;
		r->ast->nodes[ptr].type_node = base;
		*id = TYPE_ERROR;
		*node = (uint16_t)(ptr - owner);
		return 0;
	}
	return build_type(r, t, owner, id, node);
}

static char *param_name (CImpRun *r, int index, uint16_t *len)
{
	char buf[16];
	int n = snprintf(buf, sizeof(buf), "_p%d", index);

	*len = (uint16_t)n;
	return cimp_copy(r->a, buf, *len);
}

static int make_fn_args (CImpRun *r, CXType fn, uint32_t args)
{
	int count = clang_getNumArgTypes(fn);
	uint32_t last = NO_NODE;

	for (int i = 0; i < count; i++) {
		uint32_t p = cimp_node(r, NODE_VAR_DEC, NULL, 0);
		uint16_t name_len;
		uint16_t tn;
		TypeId id;

		r->ast->nodes[p].str = param_name(r, i, &name_len);
		r->ast->nodes[p].len = name_len;
		if (build_param(r, clang_getArgType(fn, i), p, &id, &tn)) return 1;
		r->ast->nodes[p].data_type = id;
		r->ast->nodes[p].type_node = tn;
		last = add_child(r, args, last, p);
	}
	if (clang_isFunctionTypeVariadic(fn)) r->ast->nodes[args].flags |= NODE_FLAG_VARARG;
	return 0;
}

static void make_fn (CImpRun *r, CDecl *d)
{
	if (!cimp_signature_ok(d->type)) {
		cimp_warn(r, "skipping C declaration '%.*s': unsupported parameter or return type",
				(int)d->spell_len, d->spell);
		return;
	}
	uint32_t args = cimp_node(r, NODE_ARGS_DEC, NULL, 0);

	if (make_fn_args(r, d->type, args)) {
		cimp_warn(r, "skipping C declaration '%.*s': parameter type not supported",
				(int)d->spell_len, d->spell);
		return;
	}
	CXType res = clang_getResultType(d->type);
	uint32_t ret = cimp_node(r, NODE_RET_DEC, NULL, 0);

	if (res.kind == CXType_Void) {
		r->ast->nodes[ret].data_type = TYPE_VOID;
	} else {
		uint16_t tn;
		TypeId id;

		if (build_type(r, res, ret, &id, &tn)) {
			cimp_warn(r, "skipping C declaration '%.*s': return type not supported",
					(int)d->spell_len, d->spell);
			return;
		}
		r->ast->nodes[ret].data_type = id;
		r->ast->nodes[ret].type_node = tn;
	}
	uint32_t node = make_top(r, NODE_EXTERN_FN_DEC, d->name, d->name_len, 0);

	sema_add_import_link(&r->c->sema, node, cimp_copy(r->a, d->name, d->name_len));
	uint32_t tail = add_child(r, node, NO_NODE, args);

	add_child(r, node, tail, ret);
	link_top(r, node);
}

static void make_var (CImpRun *r, CDecl *d)
{
	if (d->type.kind == CXType_ConstantArray || d->type.kind == CXType_IncompleteArray) {
		cimp_warn(r, "skipping C declaration '%.*s': array variables are not supported",
				(int)d->spell_len, d->spell);
		return;
	}
	uint32_t node = make_top(r, NODE_EXTERN_VAR_DEC, d->name, d->name_len, 0);

	sema_add_import_link(&r->c->sema, node, cimp_copy(r->a, d->name, d->name_len));
	uint16_t tn;
	TypeId id;

	if (build_type(r, d->type, node, &id, &tn)) {
		cimp_warn(r, "skipping C declaration '%.*s': variable type not supported",
				(int)d->spell_len, d->spell);
		return;
	}
	r->ast->nodes[node].data_type = id;
	r->ast->nodes[node].type_node = tn;
	link_top(r, node);
}

static void make_one_field (FieldEmit *e, CXCursor cur)
{
	uint16_t len;
	char *name = cimp_cxstr(e->r->a, clang_getCursorSpelling(cur), &len);

	if (!len) {
		e->failed = 1;
		return;
	}
	uint32_t field = cimp_node(e->r, NODE_FIELD_DEC, name, len);
	uint16_t tn;
	TypeId id;

	if (build_type(e->r, clang_getCursorType(cur), field, &id, &tn)) {
		e->failed = 1;
		return;
	}
	e->r->ast->nodes[field].data_type = id;
	e->r->ast->nodes[field].type_node = tn;
	e->last = add_child(e->r, e->record, e->last, field);
}

static void make_nested (FieldEmit *e, CXCursor cur)
{
	uint32_t node = cimp_node(e->r, NODE_STRUCT_DEC, NULL, 0);
	FieldEmit sub = { e->r, node, NO_NODE, 0 };

	clang_visitChildren(cur, visit_field_decl, &sub);
	if (clang_getCursorKind(cur) == CXCursor_UnionDecl)
		e->r->ast->nodes[node].flags |= NODE_FLAG_UNION;
	if (sub.failed) {
		e->failed = 1;
		return;
	}
	e->last = add_child(e->r, e->record, e->last, node);
}

static enum CXChildVisitResult visit_field_decl (CXCursor cur, CXCursor parent, CXClientData data)
{
	FieldEmit *e = data;
	enum CXCursorKind kind = clang_getCursorKind(cur);

	(void)parent;
	if (kind == CXCursor_FieldDecl) make_one_field(e, cur);
	else if ((kind == CXCursor_StructDecl || kind == CXCursor_UnionDecl)
			&& clang_Cursor_isAnonymous(cur)) make_nested(e, cur);
	return CXChildVisit_Continue;
}

static int make_record_fields (CImpRun *r, uint32_t node, CXCursor cur)
{
	FieldEmit e = { r, node, NO_NODE, 0 };

	clang_visitChildren(cur, visit_field_decl, &e);
	return e.failed;
}

static void make_incomplete (CImpRun *r, const char *name, uint16_t len)
{
	uint32_t node = make_top(r, NODE_STRUCT_DEC, name, len, 0);
	char *spell = arena_alloc(r->a, (size_t)len + 8);

	snprintf(spell, (size_t)len + 8, "struct %.*s", (int)len, name);
	cimp_ns_spell(r, node, spell, (uint16_t)strlen(spell));
	cimp_make_opaque(r, node, 1, 1, 0);
	cimp_warn(r, "C type '%.*s' has no definition; imported as a 1-byte opaque type",
			(int)len, name);
	link_top(r, node);
}

static void make_opaque_record (CImpRun *r, CXCursor cur, const char *name, uint16_t len)
{
	int is_union = clang_getCursorKind(cur) == CXCursor_UnionDecl;
	CXType t = clang_getCursorType(cur);
	uint32_t size = (uint32_t)clang_Type_getSizeOf(t);
	uint32_t align = (uint32_t)clang_Type_getAlignOf(t);
	uint32_t node = make_top(r, NODE_STRUCT_DEC, name, len,
			is_union ? NODE_FLAG_UNION : 0);

	cimp_make_opaque(r, node, size, align, is_union);
	mark_spell(r, node, cur, name, len);
	cimp_meta_new(&r->c->cimport, r->a, node, size, align);
	cimp_warn(r, "C %s '%.*s' imported as an opaque type (size %u, align %u)",
			is_union ? "union" : "struct", (int)len, name, size, align);
	link_top(r, node);
}

static int make_record_named (CImpRun *r, CXCursor cur, const char *name, uint16_t len)
{
	int is_union = clang_getCursorKind(cur) == CXCursor_UnionDecl;
	CDecl tmp = {0};

	if (!clang_isCursorDefinition(cur)) {
		make_incomplete(r, name, len);
		return 0;
	}
	tmp.cursor = cur;
	int packed = 0;
	int mode = cimp_layout_record(r, &tmp, &packed);

	if (mode == CIMP_LAYOUT_SKIP) {
		cimp_warn(r, "skipping C %s '%.*s': unsupported layout",
				is_union ? "union" : "struct", (int)len, name);
		return 1;
	}
	if (mode == CIMP_LAYOUT_OPAQUE) {
		make_opaque_record(r, cur, name, len);
		return 0;
	}
	uint16_t flags = (uint16_t)((is_union ? NODE_FLAG_UNION : 0)
			| (packed ? NODE_FLAG_PACKED : 0));
	uint32_t node = make_top(r, NODE_STRUCT_DEC, name, len, flags);

	mark_spell(r, node, cur, name, len);
	if (make_record_fields(r, node, cur)) {
		cimp_warn(r, "skipping C %s '%.*s': unsupported field type",
				is_union ? "union" : "struct", (int)len, name);
		return 1;
	}
	CXType t = clang_getCursorType(cur);
	CImportLayout *layout = cimp_meta_new(&r->c->cimport, r->a, node,
			(uint32_t)clang_Type_getSizeOf(t), (uint32_t)clang_Type_getAlignOf(t));

	cimp_meta_fields(r, &tmp, layout);
	link_top(r, node);
	return 0;
}

static int unsigned_data (TypeId id)
{
	switch (id)
	{
	case TYPE_u8: case TYPE_u16: case TYPE_u32: case TYPE_u64:
		return 1;
	default:
		return 0;
	}
}

static uint32_t enum_literal (CImpRun *r, uint64_t value, int sign)
{
	if (!sign || (int64_t)value >= 0) return cimp_literal(r, value, sign);
	uint32_t lit = cimp_literal(r, 0 - value, 1);
	uint32_t neg = cimp_node(r, NODE_NEG, NULL, 0);

	r->ast->nodes[neg].child = lit;
	return neg;
}

static enum CXChildVisitResult visit_enum (CXCursor cur, CXCursor parent, CXClientData data)
{
	EnumEmit *e = data;

	(void)parent;
	if (clang_getCursorKind(cur) != CXCursor_EnumConstantDecl)
		return CXChildVisit_Continue;
	uint16_t len;
	char *name = cimp_cxstr(e->r->a, clang_getCursorSpelling(cur), &len);

	if (!len || lexer_is_keyword(name, len)) {
		e->bad = 1;
		return CXChildVisit_Break;
	}
	uint32_t var = cimp_node(e->r, NODE_ENUM_VAL, name, len);
	uint64_t value = e->sign ? (uint64_t)clang_getEnumConstantDeclValue(cur)
			: clang_getEnumConstantDeclUnsignedValue(cur);
	uint32_t lit = enum_literal(e->r, value, e->sign);

	e->r->ast->nodes[var].child = lit;
	e->last = add_child(e->r, e->node, e->last, var);
	return CXChildVisit_Continue;
}

static int make_enum_named (CImpRun *r, CXCursor cur, const char *name, uint16_t len)
{
	CXType base = clang_getCanonicalType(clang_getEnumDeclIntegerType(cur));
	uint32_t node = make_top(r, NODE_ENUM_DEC, name, len, 0);

	mark_spell(r, node, cur, name, len);
	uint16_t tn;
	TypeId id;

	if (build_type(r, base, node, &id, &tn)) {
		cimp_warn(r, "skipping C enum '%.*s': unsupported underlying type",
				(int)len, name);
		return 1;
	}
	r->ast->nodes[node].data_type = id;
	r->ast->nodes[node].type_node = tn;
	EnumEmit e = { r, node, NO_NODE, 0, !unsigned_data(id) };

	clang_visitChildren(cur, visit_enum, &e);
	if (e.bad) {
		cimp_warn(r, "skipping C enum '%.*s': unsupported variant", (int)len, name);
		return 1;
	}
	link_top(r, node);
	return 0;
}

static void make_anon_typedef (CImpRun *r, CDecl *d, CXType canon)
{
	CXCursor decl = clang_getTypeDeclaration(canon);

	if (!clang_Cursor_isAnonymous(decl)) {
		cimp_warn(r, "skipping C declaration '%.*s': unsupported typedef target",
				(int)d->spell_len, d->spell);
		d->skip = 1;
		return;
	}

	int failed;
	if (canon.kind == CXType_Record)
		failed = make_record_named(r, decl, d->name, d->name_len);
	else failed = make_enum_named(r, decl, d->name, d->name_len);
	if (failed) d->skip = 1;
}

static void make_typedef (CImpRun *r, CDecl *d)
{
	CXType under = clang_getTypedefDeclUnderlyingType(d->cursor);
	CXType canon = clang_getCanonicalType(under);
	CDecl *target = cimp_decl_from_type(r, canon);

	if ((canon.kind == CXType_Record || canon.kind == CXType_Enum) && !target) {
		make_anon_typedef(r, d, canon);
		return;
	}
	if (target && (target->kind == CDECL_RECORD || target->kind == CDECL_ENUM)
			&& target->name && target->name_len == d->name_len
			&& memcmp(target->name, d->name, d->name_len) == 0)
		return;
	uint32_t node = make_top(r, NODE_TYPE_DEC, d->name, d->name_len, 0);

	cimp_ns_spell(r, node, d->name, d->name_len);
	uint16_t tn;
	TypeId id;

	if (build_type(r, under, node, &id, &tn)) {
		cimp_warn(r, "skipping C declaration '%.*s': unsupported typedef target",
				(int)d->spell_len, d->spell);
		d->skip = 1;
		return;
	}
	r->ast->nodes[node].data_type = id;
	r->ast->nodes[node].type_node = tn;
	link_top(r, node);
}

static void make_kind (CImpRun *r, uint8_t kind)
{
	for (uint32_t i = 0; i < r->decl_count; i++) {
		CDecl *d = r->decls + i;

		if (d->skip || !d->named || d->kind != kind) continue;
		r->loc = d->loc;
		uint32_t before = r->ast->count;

		switch (kind)
		{
		case CDECL_TYPEDEF: make_typedef(r, d); break;
		case CDECL_RECORD:
			if (make_record_named(r, d->cursor, d->name, d->name_len)) d->skip = 1;
			break;
		case CDECL_ENUM:
			if (make_enum_named(r, d->cursor, d->name, d->name_len)) d->skip = 1;
			break;
		case CDECL_FN: make_fn(r, d); break;
		case CDECL_VAR: make_var(r, d); break;
		default: break;
		}
		if (!d->skip && r->ast->count > before
				&& (kind == CDECL_TYPEDEF || kind == CDECL_RECORD || kind == CDECL_ENUM))
			d->node = before;
	}
}

void cimp_make_all (CImpRun *r)
{
	make_kind(r, CDECL_TYPEDEF);
	make_kind(r, CDECL_RECORD);
	make_kind(r, CDECL_ENUM);
	make_kind(r, CDECL_FN);
	make_kind(r, CDECL_VAR);
}
