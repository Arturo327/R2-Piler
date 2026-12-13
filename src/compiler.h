#ifndef COMPILER_H
#define COMPILER_H

#include "arena/arena.h"
#include "lexer/lexer.h"
#include "error/error.h"
#include "parser/parser.h"
#include "sema/sema.h"
#include "codegen/codegen.h"
#include "ir/ir.h"
#include "ir/opt.h"
#include "mangle/mangle.h"
#include "r2i/r2i.h"
#include "header/header.h"
#include "cimport/cimport.h"

typedef struct CompilerOpts {
	char *path;
	char *out;
	int out_owned;
	int out_explicit;
	const char *r2i_dir;
	const char *header_dir;
	const char **import_paths;
	int import_path_count;
	const char **c_include_paths;
	int c_include_count;
	const char **c_defines;
	int c_define_count;
	int c_quiet;
	Arch arch;
	OptLevel opt_level;

	int r2i;
	int header;
	int dwarf;
	int werror;
	int dump_tokens;
	int dump_ast;
	int dump_symbols;
	int dump_ir;
	int dump_opt;
	int dump_destroy;
	int no_destroy;
	int leak_report;
} CompilerOpts;

typedef struct Compiler {
	Arena arena;
	Arena ast_arena;
	Arena sym_arena;
	Arena ir_arena;
	Arena gen_arena;
	Arena opt_arena;

	ErrorReporter err;

	Lexer lexer;
	Parser parser;
	Sema sema;
	IR ir;
	CodeGen codegen;
	CImport cimport;

	char *src;
	const char *mod;
} Compiler;

void compiler_init (Compiler *comp);
int compile (Compiler *c, CompilerOpts *opts);
void compiler_destroy (Compiler *comp);

#endif
