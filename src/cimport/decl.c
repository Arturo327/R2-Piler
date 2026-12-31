#include <stdio.h>
#include <string.h>

#include "cimport/internal.h"

typedef struct CollectCtx {
	CImpRun *r;
	uint32_t depth;
} CollectCtx;

static int has_spelling (CXCursor cur)
{
	CXString s = clang_getCursorSpelling(cur);
	const char *text = clang_getCString(s);
	int named = text && text[0];

	clang_disposeString(s);
	return named;
}

static CDecl *find_cursor (CImpRun *r, CXCursor cur)
{
	CXString s = clang_getCursorUSR(cur);
	const char *usr = clang_getCString(s);
	uint32_t idx;
	int found = usr && cimp_map_get(&r->usrs, usr, (uint16_t)strlen(usr), &idx);

	clang_disposeString(s);
	return found ? r->decls + idx : NULL;
}

CDecl *cimp_decl_from_type (CImpRun *r, CXType t)
{
	if (t.kind == CXType_Elaborated) t = clang_Type_getNamedType(t);
	if (t.kind == CXType_Typedef || t.kind == CXType_Record
			|| t.kind == CXType_Enum)
		return find_cursor(r, clang_getTypeDeclaration(t));
	return NULL;
}

static void push_decl (CImpRun *r, const CDecl *d)
{
	if (r->decl_count >= r->decl_cap) {
		uint32_t old = r->decl_cap;

		r->decl_cap = old ? old << 1 : 32;
		r->decls = arena_realloc(r->a, r->decls, sizeof(CDecl) * old,
				sizeof(CDecl) * r->decl_cap);
	}
	r->decls[r->decl_count] = *d;
	r->decl_count++;
}

static int skip_fn (CImpRun *r, CDecl *d)
{
	enum CXLinkageKind link = clang_getCursorLinkage(d->cursor);

	if (link != CXLinkage_External && link != CXLinkage_UniqueExternal) {
		cimp_warn(r, "skipping C function '%.*s': static or internal linkage",
				(int)d->spell_len, d->spell);
		return 1;
	}
	if (clang_isCursorDefinition(d->cursor)) {
		cimp_warn(r, "skipping C function '%.*s': defined in the header",
				(int)d->spell_len, d->spell);
		return 1;
	}
	if (d->type.kind == CXType_FunctionNoProto) {
		cimp_warn(r, "skipping C function '%.*s': function without a prototype",
				(int)d->spell_len, d->spell);
		return 1;
	}
	return 0;
}

static int skip_var (CImpRun *r, CDecl *d)
{
	enum CXLinkageKind link = clang_getCursorLinkage(d->cursor);

	if (link != CXLinkage_External && link != CXLinkage_UniqueExternal) {
		cimp_warn(r, "skipping C variable '%.*s': static or internal linkage",
				(int)d->spell_len, d->spell);
		return 1;
	}
	if (clang_isCursorDefinition(d->cursor)) {
		cimp_warn(r, "skipping C variable '%.*s': defined in the header",
				(int)d->spell_len, d->spell);
		return 1;
	}
	return 0;
}

static void add_decl (CImpRun *r, CXCursor cur, uint8_t kind)
{
	CDecl *prev = find_cursor(r, cur);

	if (prev) {
		if (kind == CDECL_RECORD && clang_isCursorDefinition(cur)
				&& !clang_isCursorDefinition(prev->cursor)) {
			prev->cursor = cur;
			prev->type = clang_getCursorType(cur);
		}
		return;
	}
	CDecl d = {0};
	uint16_t usr_len;

	d.node = NO_NODE;
	d.cursor = cur;
	d.kind = kind;
	d.usr = cimp_cxstr(r->a, clang_getCursorUSR(cur), &usr_len);
	d.loc = r->loc;
	d.spell = cimp_cxstr(r->a, clang_getCursorSpelling(cur), &d.spell_len);
	d.anonymous = d.spell_len == 0;
	if ((kind == CDECL_RECORD || kind == CDECL_ENUM) && clang_Cursor_isAnonymous(cur)) {
		d.spell = "";
		d.spell_len = 0;
		d.anonymous = 1;
	}
	d.type = clang_getCursorType(cur);
	if ((kind == CDECL_FN && skip_fn(r, &d))
			|| (kind == CDECL_VAR && skip_var(r, &d)))
		d.skip = 1;
	push_decl(r, &d);
	cimp_map_put(&r->usrs, r->a, d.usr, (uint16_t)strlen(d.usr),
			r->decl_count - 1);
}

static void collect_nested (CImpRun *r, CXCursor cur, uint32_t depth);

static enum CXChildVisitResult visit_nested (CXCursor cur, CXCursor parent, CXClientData data)
{
	CollectCtx *ctx = data;
	enum CXCursorKind kind = clang_getCursorKind(cur);

	(void)parent;
	if (kind != CXCursor_StructDecl && kind != CXCursor_UnionDecl
			&& kind != CXCursor_EnumDecl)
		return CXChildVisit_Continue;
	if (!clang_Cursor_isAnonymous(cur) && has_spelling(cur) && ctx->depth <= 16) {
		uint8_t decl_kind = kind == CXCursor_EnumDecl ? CDECL_ENUM : CDECL_RECORD;

		add_decl(ctx->r, cur, decl_kind);
	}
	collect_nested(ctx->r, cur, ctx->depth + 1);
	return CXChildVisit_Continue;
}

static void collect_nested (CImpRun *r, CXCursor cur, uint32_t depth)
{
	CollectCtx ctx = { r, depth };

	if (depth > 16) return;
	clang_visitChildren(cur, visit_nested, &ctx);
}

static enum CXChildVisitResult visit_top (CXCursor cur, CXCursor parent, CXClientData data)
{
	CollectCtx *ctx = data;
	enum CXCursorKind kind = clang_getCursorKind(cur);

	switch (kind)
	{
	case CXCursor_FunctionDecl:
		add_decl(ctx->r, cur, CDECL_FN);
		break;
	case CXCursor_VarDecl:
		add_decl(ctx->r, cur, CDECL_VAR);
		break;
	case CXCursor_TypedefDecl:
		add_decl(ctx->r, cur, CDECL_TYPEDEF);
		collect_nested(ctx->r, cur, 1);
		break;
	case CXCursor_StructDecl: case CXCursor_UnionDecl:
		if (!clang_Cursor_isAnonymous(cur) && has_spelling(cur) && ctx->depth <= 16)
			add_decl(ctx->r, cur, CDECL_RECORD);
		collect_nested(ctx->r, cur, 1);
		break;
	case CXCursor_EnumDecl:
		if (!clang_Cursor_isAnonymous(cur) && has_spelling(cur) && ctx->depth <= 16)
			add_decl(ctx->r, cur, CDECL_ENUM);
		break;
	default:
		break;
	}
	(void)parent;
	return CXChildVisit_Continue;
}

void cimp_collect (CImpRun *r, uint32_t tu)
{
	CollectCtx ctx = { r, 0 };
	CXTranslationUnit unit = r->tus[tu];

	clang_visitChildren(clang_getTranslationUnitCursor(unit), visit_top, &ctx);
}

static int valid_name (const char *s, uint16_t len)
{
	if (!len) return 0;
	if (lexer_is_keyword(s, len)) return 0;
	if (len >= 5 && memcmp(s, "__r2_", 5) == 0) return 0;
	if (len >= 4 && memcmp(s, "_r2_", 4) == 0) return 0;
	return !(len == 4 && memcmp(s, "main", 4) == 0);
}

static CDecl *type_target (CImpRun *r, CDecl *d)
{
	CXType t = d->type;

	if (d->kind == CDECL_TYPEDEF) t = clang_getTypedefDeclUnderlyingType(d->cursor);
	return cimp_decl_from_type(r, clang_getCanonicalType(t));
}

static void take_type_name (CImpRun *r, CDecl *d, const char *name, uint16_t len)
{
	d->name = name;
	d->name_len = len;
	d->named = 1;
	cimp_map_put(&r->types, r->a, name, len, (uint32_t)(d - r->decls));
}

static char *make_name (CImpRun *r, const char *prefix, const char *base, uint16_t base_len, const char *suffix)
{
	size_t plen = strlen(prefix);
	size_t slen = strlen(suffix);
	char *out = arena_alloc(r->a, plen + base_len + slen + 1);

	memcpy(out, prefix, plen);
	memcpy(out + plen, base, base_len);
	memcpy(out + plen + base_len, suffix, slen + 1);
	return out;
}

static int name_free (CImpRun *r, const char *name, uint16_t len)
{
	if (cimp_map_get(&r->ordinary, name, len, NULL)) return 0;
	if (cimp_map_get(&r->types, name, len, NULL)) return 0;
	return 1;
}

static void rename_type (CImpRun *r, CDecl *d)
{
	char *name = make_name(r, "", d->spell, d->spell_len, "_t");
	uint16_t len = (uint16_t)(d->spell_len + 2);

	if (!name_free(r, name, len)) {
		name = make_name(r, "_C_", d->spell, d->spell_len, "");
		len = (uint16_t)(d->spell_len + 3);
	}
	for (int i = 0; !name_free(r, name, len) && i < 1000; i++) {
		char num[16];

		snprintf(num, sizeof(num), "_%d", i);
		name = make_name(r, "_C_", d->spell, d->spell_len, num);
		len = (uint16_t)(d->spell_len + 3 + strlen(num));
	}
	if (!name_free(r, name, len)) {
		d->skip = 1;
		return;
	}
	take_type_name(r, d, name, len);
	cimp_warn(r, "C type '%.*s' was renamed to '%.*s' to avoid a name collision",
			(int)d->spell_len, d->spell, (int)len, name);
}

static void assign_type (CImpRun *r, CDecl *d)
{
	uint32_t other;

	if (!valid_name(d->spell, d->spell_len)) {
		cimp_warn(r, "skipping C type '%.*s': the name is reserved in R2",
				(int)d->spell_len, d->spell);
		d->skip = 1;
		return;
	}
	if (cimp_map_get(&r->ordinary, d->spell, d->spell_len, NULL)) {
		rename_type(r, d);
		return;
	}
	if (!cimp_map_get(&r->types, d->spell, d->spell_len, &other)) {
		take_type_name(r, d, d->spell, d->spell_len);
		return;
	}
	if (type_target(r, d) == r->decls + other) {
		d->quiet = 1;
		d->skip = 1;
		return;
	}
	rename_type(r, d);
}

static void assign_ordinary (CImpRun *r, CDecl *d)
{
	if (!valid_name(d->spell, d->spell_len)) {
		cimp_warn(r, "skipping C declaration '%.*s': the name is reserved in R2",
				(int)d->spell_len, d->spell);
		d->skip = 1;
		return;
	}
	if (!name_free(r, d->spell, d->spell_len)) {
		cimp_warn(r, "skipping C declaration '%.*s': the name is already used",
				(int)d->spell_len, d->spell);
		d->skip = 1;
		return;
	}
	d->name = d->spell;
	d->name_len = d->spell_len;
	d->named = 1;
	cimp_map_put(&r->ordinary, r->a, d->name, d->name_len, (uint32_t)(d - r->decls));
}

void cimp_assign_names (CImpRun *r)
{
	for (uint32_t i = 0; i < r->decl_count; i++) {
		CDecl *d = r->decls + i;

		if (d->skip || (d->kind != CDECL_FN && d->kind != CDECL_VAR)) continue;
		r->loc = d->loc;
		assign_ordinary(r, d);
	}
	for (uint32_t i = 0; i < r->decl_count; i++) {
		CDecl *d = r->decls + i;

		if (d->skip || d->kind == CDECL_FN || d->kind == CDECL_VAR) continue;
		r->loc = d->loc;
		if (d->anonymous) {
			d->skip = 1;
			continue;
		}
		assign_type(r, d);
	}
}