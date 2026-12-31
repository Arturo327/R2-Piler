#ifndef R2I_INTERNAL_H
#define R2I_INTERNAL_H

#include "cimport/cimport.h"
#include "r2i/r2i.h"

void r2i_printf (R2i *r, const char *fmt, ...);
void r2i_indent (R2i *r, int depth);

void r2i_build_types (R2i *r);
void r2i_collect_imports (R2i *r);
void r2i_print_type (R2i *r, TypeId type);

void r2i_make_templates (R2i *r);
void r2i_mark_template_imports (R2i *r);
int r2i_has_templates_class (Sema *s, uint32_t cls);
void r2i_make_decls (R2i *r);
void r2i_make_decl (R2i *r, ASTNode *n);
void r2i_make_c_namespaces (R2i *r);
void r2i_make_decl_positions (R2i *r);
void r2i_make_init (R2i *r);
void r2i_make_struct (R2i *r, ASTNode *n);
void r2i_make_class (R2i *r, ASTNode *n);
void r2i_make_enum (R2i *r, ASTNode *n);
void r2i_make_alias (R2i *r, ASTNode *n, int is_newtype);
void r2i_make_global (R2i *r, ASTNode *n, int is_extern);
void r2i_make_fn (R2i *r, ASTNode *n, int is_extern);
void r2i_make_method (R2i *r, ASTNode *n);
void r2i_make_syn_meta (R2i *r, IRFn *fn, TypeId var_type);
void emit_fx (R2i *r, IRFn *fn, int vararg);
void r2i_make_ret_alias (R2i *r, IRFn *fn);
void r2i_make_ret_destroy (R2i *r, IRFn *fn);

void r2i_print_expr (R2i *r, uint32_t idx);

#endif
