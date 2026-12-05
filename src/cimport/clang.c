#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cimport/internal.h"

char *cimp_copy (Arena *a, const char *s, uint16_t len)
{
	char *out = arena_alloc(a, (size_t)len + 1);

	if (len) memcpy(out, s, len);
	out[len] = '\0';
	return out;
}

char *cimp_cxstr (Arena *a, CXString s, uint16_t *len)
{
	const char *text = clang_getCString(s);
	size_t n = text ? strlen(text) : 0;
	char *out = arena_alloc(a, n + 1);

	if (n) memcpy(out, text, n);
	out[n] = '\0';
	clang_disposeString(s);
	*len = (uint16_t)n;
	return out;
}

static void collect_args (CImpRun *r, const char ***out, int *out_count)
{
	const CompilerOpts *o = r->opts;
	int total = 3 + (o->c_include_count + o->c_define_count) * 2;
	const char **args = arena_alloc(r->a, sizeof(char *) * (size_t)total);
	int n = 0;

	args[n++] = "-x";
	args[n++] = "c";
	args[n++] = "-std=gnu11";
	for (int i = 0; i < o->c_include_count; i++) {
		args[n++] = "-I";
		args[n++] = o->c_include_paths[i];
	}
	for (int i = 0; i < o->c_define_count; i++) {
		args[n++] = "-D";
		args[n++] = o->c_defines[i];
	}
	*out = args;
	*out_count = n;
}

static const char *diag_text (const char *msg)
{
	if (strncmp(msg, "error: ", 7) == 0) return msg + 7;
	if (strncmp(msg, "fatal error: ", 13) == 0) return msg + 13;
	return msg;
}

static int report_diags (CImpRun *r, CXTranslationUnit tu)
{
	int bad = 0;
	unsigned count = clang_getNumDiagnostics(tu);

	for (unsigned i = 0; i < count; i++) {
		CXDiagnostic diag = clang_getDiagnostic(tu, i);
		enum CXDiagnosticSeverity sev = clang_getDiagnosticSeverity(diag);

		if (sev >= CXDiagnostic_Error) {
			uint16_t len;
			char *msg = cimp_cxstr(r->a, clang_formatDiagnostic(diag, 0), &len);

			error_report(&r->c->err, ERR_ERROR, r->loc, "%s", diag_text(msg));
			bad = 1;
		}
		clang_disposeDiagnostic(diag);
	}
	if (bad) r->failed = 1;
	return bad;
}

static void push_tu (CImpRun *r, CXTranslationUnit tu)
{
	if (r->tu_count >= r->tu_cap) {
		uint32_t old = r->tu_cap;

		r->tu_cap = old ? old << 1 : 4;
		r->tus = arena_realloc(r->a, r->tus, sizeof(CXTranslationUnit) * old,
				sizeof(CXTranslationUnit) * r->tu_cap);
	}
	r->tus[r->tu_count++] = tu;
}

static int finish_parse (CImpRun *r, CXTranslationUnit tu, uint32_t *tu_index)
{
	*tu_index = r->tu_count;
	push_tu(r, tu);
	return 0;
}

int cimp_parse_tu (CImpRun *r, const char *path, uint32_t *tu_index)
{
	const char **args;
	int argc;

	collect_args(r, &args, &argc);
	CXTranslationUnit tu;
	enum CXErrorCode code = clang_parseTranslationUnit2(r->index, path, args, argc, NULL, 0,
			CXTranslationUnit_SkipFunctionBodies | CXTranslationUnit_KeepGoing, &tu);

	if (code != CXError_Success) {
		cimp_error(r, "libclang could not parse C header '%s' (error %d)",
				path, (int)code);
		return 1;
	}
	if (report_diags(r, tu)) {
		clang_disposeTranslationUnit(tu);
		return 1;
	}
	return finish_parse(r, tu, tu_index);
}

int cimp_parse_include (CImpRun *r, const char *name, uint16_t len, uint32_t *tu_index)
{
	static const char virtual_name[] = "r2_cimport_input.c";
	size_t total = len + 16;
	char *contents = arena_alloc(r->a, total);

	snprintf(contents, total, "#include <%.*s>\n", (int)len, name);
	struct CXUnsavedFile file = { virtual_name, contents,
			(unsigned long)strlen(contents) };
	const char **args;
	int argc;

	collect_args(r, &args, &argc);
	CXTranslationUnit tu;
	enum CXErrorCode code = clang_parseTranslationUnit2(r->index, virtual_name, args, argc, &file, 1,
			CXTranslationUnit_SkipFunctionBodies | CXTranslationUnit_KeepGoing, &tu);

	if (code != CXError_Success) {
		cimp_error(r, "libclang could not parse C header '%.*s' (error %d)",
				(int)len, name, (int)code);
		return 1;
	}
	if (report_diags(r, tu)) {
		clang_disposeTranslationUnit(tu);
		return 1;
	}
	return finish_parse(r, tu, tu_index);
}