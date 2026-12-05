#include <string.h>

#include "cimport/internal.h"
#include "sema/common.h"

typedef struct LItem {
	uint32_t size;
	uint32_t align;
	uint32_t actual;
	uint8_t anon;
} LItem;

typedef struct LScan {
	LItem *items;
	uint32_t count;
	uint32_t cap;
	uint32_t size;
	uint32_t align;
	int opaque;
	int skip;
	int is_union;
	Arena *arena;
} LScan;

typedef struct MetaCtx {
	CImpRun *r;
	CImportField *fields;
	uint32_t count;
	uint32_t cap;
} MetaCtx;

static uint32_t cx_size (CXType t)
{
	long long v = clang_Type_getSizeOf(t);

	if (v < 0) return 0;
	return (uint32_t)v;
}

static uint32_t cx_align (CXType t)
{
	long long v = clang_Type_getAlignOf(t);

	if (v < 0) return 0;
	return (uint32_t)v;
}

static int has_name (CXCursor cur)
{
	CXString s = clang_getCursorSpelling(cur);
	const char *text = clang_getCString(s);
	int named = text && text[0];

	clang_disposeString(s);
	return named;
}

static void push_item (LScan *s, uint32_t size, uint32_t align, uint32_t actual, int anon)
{
	LItem *item;

	if (s->count >= s->cap) {
		uint32_t old = s->cap;

		s->cap = old ? old << 1 : 8;
		s->items = arena_realloc(s->arena, s->items, sizeof(LItem) * old,
				sizeof(LItem) * s->cap);
	}
	item = s->items + s->count++;
	item->size = size;
	item->align = align;
	item->actual = actual;
	item->anon = (uint8_t)(anon != 0);
}

static int bad_field_type (CXType t)
{
	t = clang_getCanonicalType(t);
	switch (t.kind)
	{
	case CXType_Record: {
		CXCursor decl = clang_getTypeDeclaration(t);

		if (clang_Cursor_isAnonymous(decl)) return 1;
		return clang_Type_getSizeOf(t) < 0;
	}
	case CXType_Complex: case CXType_Atomic: case CXType_LongDouble:
	case CXType_Float128: case CXType_Float16: case CXType_BFloat16:
	case CXType_Int128: case CXType_UInt128:
		return 1;
	default:
		return 0;
	}
}

typedef struct BadScan {
	int bad;
	int depth;
} BadScan;

static int record_bad (CXCursor cur, int depth);

static enum CXChildVisitResult visit_bad (CXCursor cur, CXCursor parent, CXClientData data)
{
	BadScan *s = data;
	enum CXCursorKind kind = clang_getCursorKind(cur);

	(void)parent;
	if (kind == CXCursor_FieldDecl) {
		CXType t = clang_getCursorType(cur);

		if (clang_Cursor_isBitField(cur) || !has_name(cur)
				|| t.kind == CXType_IncompleteArray || bad_field_type(t))
			s->bad = 1;
	} else if ((kind == CXCursor_StructDecl || kind == CXCursor_UnionDecl)
			&& clang_Cursor_isAnonymous(cur)) {
		if (record_bad(cur, s->depth + 1)) s->bad = 1;
	}
	return CXChildVisit_Continue;
}

static int record_bad (CXCursor cur, int depth)
{
	BadScan s = { 0, depth };

	if (depth > 16) return 0;
	clang_visitChildren(cur, visit_bad, &s);
	return s.bad;
}

static enum CXChildVisitResult visit_field (CXCursor cur, CXCursor parent, CXClientData data)
{
	LScan *s = data;
	enum CXCursorKind kind = clang_getCursorKind(cur);

	(void)parent;
	if (kind == CXCursor_FieldDecl) {
		CXType t = clang_getCursorType(cur);

		if (clang_Cursor_isBitField(cur) || !has_name(cur)
				|| bad_field_type(t) || t.kind == CXType_IncompleteArray) {
			s->opaque = 1;
			return CXChildVisit_Continue;
		}
		uint32_t size = cx_size(t);
		uint32_t align = cx_align(t);
		long long off = clang_Cursor_getOffsetOfField(cur);

		if (!size || !align || align > 8 || off < 0) {
			s->skip = 1;
			return CXChildVisit_Continue;
		}
		push_item(s, size, align, (uint32_t)(off / 8), 0);
		return CXChildVisit_Continue;
	}
	if (kind == CXCursor_StructDecl || kind == CXCursor_UnionDecl) {
		CXType t = clang_getCursorType(cur);
		uint32_t size = cx_size(t);
		uint32_t align = cx_align(t);

		if (!clang_Cursor_isAnonymous(cur)) return CXChildVisit_Continue;
		if (!size || !align || align > 8 || record_bad(cur, 0)) {
			s->opaque = 1;
			return CXChildVisit_Continue;
		}
		push_item(s, size, align, 0, 1);
	}
	return CXChildVisit_Continue;
}

static int layout_ok (LScan *s, int packed)
{
	uint32_t off = 0;
	uint32_t align = 1;

	if (s->is_union) {
		for (uint32_t i = 0; i < s->count; i++) {
			LItem *it = s->items + i;

			if (!packed && !it->anon && it->actual != 0) return 0;
			if (it->size > off) off = it->size;
			if (it->align > align) align = it->align;
		}
		if (packed) align = 1;
		else off = (off + align - 1) / align * align;
		return off == s->size && align == s->align;
	}
	for (uint32_t i = 0; i < s->count; i++) {
		LItem *it = s->items + i;

		if (!packed) off = (off + it->align - 1) / it->align * it->align;
		if (!packed && !it->anon && it->actual != off) return 0;
		off += it->size;
		if (it->align > align) align = it->align;
	}
	if (packed) align = 1;
	else off = (off + align - 1) / align * align;
	return off == s->size && align == s->align;
}

static int opaque_ok (LScan *s)
{
	uint32_t align = s->align;

	if (s->size == 0 || s->size < align) return 0;
	return align == 1 || align == 2 || align == 4 || align == 8;
}

int cimp_layout_record (CImpRun *r, CDecl *d, int *is_packed)
{
	LScan s = {0};
	CXType t = clang_getCursorType(d->cursor);

	s.arena = r->a;
	s.is_union = clang_getCursorKind(d->cursor) == CXCursor_UnionDecl;
	long long size = clang_Type_getSizeOf(t);
	long long align = clang_Type_getAlignOf(t);

	if (size <= 0 || align <= 0 || align > 8) return CIMP_LAYOUT_SKIP;
	s.size = (uint32_t)size;
	s.align = (uint32_t)align;
	clang_visitChildren(d->cursor, visit_field, &s);
	if (s.skip) return CIMP_LAYOUT_SKIP;
	if (s.opaque) return opaque_ok(&s) ? CIMP_LAYOUT_OPAQUE : CIMP_LAYOUT_SKIP;
	if (layout_ok(&s, 0)) {
		*is_packed = 0;
		return CIMP_LAYOUT_FIELDS;
	}
	if (layout_ok(&s, 1)) {
		*is_packed = 1;
		return CIMP_LAYOUT_FIELDS;
	}
	return opaque_ok(&s) ? CIMP_LAYOUT_OPAQUE : CIMP_LAYOUT_SKIP;
}

static uint32_t array_field (CImpRun *r, const char *name, uint16_t len, TypeId elem, uint32_t count)
{
	uint32_t node = cimp_node(r, NODE_FIELD_DEC, cimp_copy(r->a, name, len), len);
	uint32_t arr = cimp_node(r, NODE_TYPE_ARRAY, NULL, 0);
	uint32_t dim = cimp_literal(r, count, 0);

	r->ast->nodes[arr].child = dim;
	r->ast->nodes[arr].data_type = elem;
	r->ast->nodes[arr].type_node = NO_TYPE_NODE;
	r->ast->nodes[node].type_node = (uint16_t)(arr - node);
	return node;
}

static TypeId align_type (uint32_t align)
{
	switch (align)
	{
	case 1: return TYPE_u8;
	case 2: return TYPE_u16;
	case 4: return TYPE_u32;
	default: return TYPE_u64;
	}
}

void cimp_make_opaque (CImpRun *r, uint32_t node, uint32_t size, uint32_t align, int is_union)
{
	uint32_t first = cimp_node(r, NODE_FIELD_DEC, cimp_copy(r->a, "_align", 6), 6);

	r->ast->nodes[first].data_type = align_type(align);
	if (is_union) {
		uint32_t body = array_field(r, "_body", 5, TYPE_u8, size);

		r->ast->nodes[first].next_bro = body;
	} else if (size > align) {
		uint32_t tail = array_field(r, "_tail", 5, TYPE_u8, size - align);

		r->ast->nodes[first].next_bro = tail;
	}
	r->ast->nodes[node].child = first;
}

CImportLayout *cimp_meta_new (CImport *ci, Arena *a, uint32_t node, uint32_t size, uint32_t align)
{
	if (ci->layout_count >= ci->layout_cap) {
		uint32_t old = ci->layout_cap;

		ci->layout_cap = old ? old << 1 : 8;
		ci->layouts = arena_realloc(a, ci->layouts, sizeof(CImportLayout) * old,
				sizeof(CImportLayout) * ci->layout_cap);
	}
	CImportLayout *l = ci->layouts + ci->layout_count++;
	l->node = node;
	l->size = size;
	l->align = align;
	l->field_count = 0;
	l->fields = NULL;
	return l;
}

static void meta_push (MetaCtx *ctx, CXCursor cur)
{
	if (clang_Cursor_isBitField(cur) || !has_name(cur)) return;
	long long off = clang_Cursor_getOffsetOfField(cur);

	if (off < 0 || off % 8) return;
	uint16_t len;
	char *name = cimp_cxstr(ctx->r->a, clang_getCursorSpelling(cur), &len);

	if (ctx->count >= ctx->cap) {
		uint32_t old = ctx->cap;

		ctx->cap = old ? old << 1 : 8;
		ctx->fields = arena_realloc(ctx->r->a, ctx->fields,
				sizeof(CImportField) * old, sizeof(CImportField) * ctx->cap);
	}
	CImportField *f = ctx->fields + ctx->count++;
	f->name = name;
	f->len = len;
	f->offset = (uint32_t)(off / 8);
}

static enum CXChildVisitResult visit_meta (CXCursor cur, CXCursor parent, CXClientData data)
{
	MetaCtx *ctx = data;

	(void)parent;
	if (clang_getCursorKind(cur) == CXCursor_FieldDecl) meta_push(ctx, cur);
	return CXChildVisit_Continue;
}

void cimp_meta_fields (CImpRun *r, CDecl *d, CImportLayout *layout)
{
	MetaCtx ctx = { r, NULL, 0, 0 };

	clang_visitChildren(d->cursor, visit_meta, &ctx);
	layout->fields = ctx.fields;
	layout->field_count = (uint16_t)ctx.count;
}

static int check_size (CImportLayout *l, ASTNode *n, Type *t, ErrorReporter *err)
{
	if (t->size == l->size && t->align == l->align) return 0;
	error_report(err, ERR_ERROR, node_loc(n),
			"C struct '%.*s' layout mismatch: C uses %u bytes (align %u),"
			" R2 produced %u (align %u)",
			(int)n->len, n->str, l->size, l->align, t->size, t->align);
	return 1;
}

static int check_fields (CImportLayout *l, ASTNode *n, TypeId id, ErrorReporter *err)
{
	int bad = 0;

	for (uint16_t i = 0; i < l->field_count; i++) {
		CImportField *f = l->fields + i;
		StructField *sf = find_field(id, f->name, f->len);

		if (sf && sf->offset == f->offset) continue;
		error_report(err, ERR_ERROR, node_loc(n),
				"C field '%.*s' of struct '%.*s' is at offset %u,"
				" R2 placed it at %u", (int)f->len, f->name,
				(int)n->len, n->str, f->offset, sf ? sf->offset : 0);
		bad = 1;
	}
	return bad;
}

int cimp_verify_layouts (CImport *ci, Sema *sema, ErrorReporter *err)
{
	int bad = 0;

	for (uint32_t i = 0; i < ci->layout_count; i++) {
		CImportLayout *l = ci->layouts + i;
		ASTNode *n = sema->ast->nodes + l->node;

		if (n->sym == NO_SYMBOL) continue;
		Symbol *sym = sema->table.symbols + n->sym;
		TypeId id = sym->type;

		if (id == TYPE_ERROR || type_kind(id) != TK_STRUCT) continue;
		if (check_size(l, n, types + id, err)) {
			bad = 1;
			continue;
		}
		if (check_fields(l, n, id, err)) bad = 1;
	}
	return bad;
}
