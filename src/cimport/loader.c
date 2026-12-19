#include <dlfcn.h>

#include "compiler.h"
#include "cimport/plugin.h"
#include "sema/common.h"

#define CIMPORT_LIB "libcimport.so"

static uint32_t first_c_import (Compiler *c)
{
	AST *ast = &c->parser.ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro)
		if (ast->nodes[idx].type == NODE_IMPORT_DEC
				&& ast->nodes[idx].op == IMPORT_LANG_C)
			return idx;
	return NO_NODE;
}

static void report_load_error (Compiler *c, uint32_t node, const char *what)
{
	const char *msg = dlerror();
	ErrorLoc loc = error_string_loc(&c->err, node_loc(c->parser.ast.nodes + node));

	error_report(&c->err, ERR_ERROR, loc,
			"%s %s: %s", what, CIMPORT_LIB, msg ? msg : "unknown error");
}

int cimport_run (Compiler *c, const CompilerOpts *opts)
{
	uint32_t node = first_c_import(c);

	if (node == NO_NODE) return 0;
	void *lib = dlopen(CIMPORT_LIB, RTLD_LAZY | RTLD_LOCAL);

	if (!lib) {
		report_load_error(c, node, "cannot load");
		return 1;
	}
	CImpRunFn run = (CImpRunFn)dlsym(lib, CIMP_PLUGIN_RUN);
	if (!run) {
		report_load_error(c, node, "cannot resolve symbols in");
		return 1;
	}
	c->cimport.lib = lib;
	return run(c, opts);
}

void cimport_post_sema (Compiler *c)
{
	if (!c->cimport.lib) return;
	CImpPostFn post = (CImpPostFn)dlsym(c->cimport.lib, CIMP_PLUGIN_POST_SEMA);

	if (post) post(c);
}
