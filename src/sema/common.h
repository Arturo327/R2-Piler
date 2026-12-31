#ifndef COMMON_H
#define COMMON_H

#include "sema/sema.h"
#include "sema/overload.h"
#include "parser/operators.h"
#include "cimport/cimport.h"

ErrorLoc node_loc (ASTNode *n);
uint32_t sema_find_symbol (Sema *s, char *name, uint16_t len);
uint32_t sema_lookup (Sema *s, const char *name, uint16_t len);
TypeId sema_lookup_type (Sema *s, const char *name, uint16_t len, int in_import);
ImportedDecl *imports_lookup (Sema *s, const char *name, uint16_t len);
int imports_qualified_module (Sema *s, const char *name, uint16_t len, uint32_t *mod, uint16_t *sep);
int imports_bound_item (Sema *s, const char *name, uint16_t len, uint32_t *mod, ImportedDecl **item);
int imports_reexport_module (Sema *s, ImportModule *m, const char *name, uint16_t len, uint32_t *origin);
void imports_check_collisions (Sema *s);
TypeId resolve_type_node (Sema *s, ASTNode *n);
TypeId resolve_type_spec (Sema *s, ASTNode *owner, uint8_t *done, int *deferred);
void resolve_fn_types (Sema *s, uint32_t idx);
int enum_const_value (Sema *s, uint32_t idx, TypeId enum_id, uint64_t *out);
uint32_t sema_wrap_deref (Sema *s, uint32_t child, TypeId to_type);
uint32_t sema_wrap_addr (Sema *s, uint32_t child);
uint32_t sema_ref_value (Sema *s, uint32_t idx);
uint32_t sema_make_id (Sema *s, ASTNode *src);

uint32_t sema_declare (Sema *s, uint32_t decl_node, SymKind kind, TypeId type);
static inline CImportKey *sema_cimp_key (Sema *s, uint32_t node)
{
	return s->cimport ? cimp_key_for_node(s->cimport, node) : NULL;
}
uint32_t sema_declare_named (Sema *s, uint32_t decl_node, const char *name,
		uint16_t len, SymKind kind, TypeId type);
uint32_t sema_rename_symbol (Sema *s, uint32_t sym, const char *name, uint16_t len);
TypeId build_fn_value (Sema *s, uint32_t idx);
uint32_t sema_new_node (Sema *s, const ASTNode *node);
void reserve_cast_nodes (Sema *s);
void check_module_decls (Sema *s);
void sema_decl_type (Sema *s, uint32_t idx);
void sema_resolve_types (Sema *s);
void sema_resolve_types_retry (Sema *s);
void sema_finalize_types (Sema *s);
uint32_t sema_wrap_cast (Sema *s, uint32_t child, TypeId to_type);
int sema_target_is_param (Sema *s, uint32_t idx);
void check_global_var_init (Sema *s, uint32_t idx);

void record_init_order (Sema *s, uint32_t idx);
void record_static (Sema *s, uint32_t idx);
void check_var_init_type (Sema *s, ASTNode *n, TypeId init_type);
void check_storage_decl (Sema *s, ASTNode *n);
void check_const_init (Sema *s, ASTNode *n);
void infer_array_dims (Sema *s, uint32_t decl_idx);
void check_array_init (Sema *s, uint32_t decl_idx);
void check_array_init_at (Sema *s, TypeId arr, uint32_t init_idx);
int dim_value (Sema *s, uint32_t idx, uint64_t *out);
void sema_decl_struct (Sema *s, uint32_t idx);
void sema_prepare_classes (Sema *s);
void sema_layout_structs (Sema *s);
void check_struct_init (Sema *s, uint32_t init_idx, TypeId st);
int as_struct_init (Sema *s, uint32_t idx, TypeId st);

const char *type_display_name (TypeId type);
void warn_bitfield_truncation (Sema *s, const StructField *f, uint32_t value);
uint32_t force_cast (Sema *s, uint32_t child, TypeId child_type, TypeId target, int *ok);
TypeId finalize_type (Sema *s, uint32_t idx, TypeId type);
TypeId try_fold_unary (Sema *s, uint32_t idx);
void try_fold_binary (Sema *s, uint32_t idx);
int is_literal_node (Sema *s, uint32_t idx);
int lit_node_bits (Sema *s, ASTNode *n, uint64_t *out);

typedef struct UnifyCtx {
	Sema *s;
	uint32_t idx;
	uint32_t *left;
	uint32_t *right;
	TypeId *l;
	TypeId *r;
} UnifyCtx;

int unify_operands (UnifyCtx *ctx);

TypeId check_expr (Sema *s, uint32_t idx);
TypeId check_expr_expect (Sema *s, uint32_t idx, TypeId want);
int check_cond (Sema *s, uint32_t cond, int alw_err);
int expr_has_effect (Sema *s, uint32_t idx);
int is_null_value (Sema *s, uint32_t idx);
void check_inc_dec (Sema *s, uint32_t idx);
void sym_write (Sema *s, uint32_t sym, uint32_t node);
void check_multi_assign (Sema *s, uint32_t idx);
void sym_set_stack_slice (Sema *s, uint32_t sym, uint32_t rhs);
void warn_stack_return (Sema *s, uint32_t val, TypeId ret);
int sema_dims_match (TypeId arg, TypeId param);
int sema_ref_types_match (TypeId got, TypeId want);
int sema_array_slice_compat (TypeId arg, TypeId param);
int sema_const_compat (TypeId from, TypeId to);
int sema_implicit_cast_ok (TypeId from, TypeId to);
int sema_any_packable (TypeId type);
int float_binary_ok (uint8_t node_type);
void check_call_args (Sema *s, uint32_t call_idx, uint32_t fn_idx);
void check_fn_dec (Sema *s, uint32_t idx);
void check_extern_fn (Sema *s, uint32_t idx);
void check_fn_defaults_all (Sema *s);
void check_fn_defaults (Sema *s, uint32_t idx);
void check_var_dec (Sema *s, uint32_t idx);
TypeId check_new (Sema *s, uint32_t idx);
TypeId check_new_ctor (Sema *s, uint32_t idx);
void mark_placement (Sema *s, uint32_t sym, uint32_t init);
void check_delete (Sema *s, uint32_t idx);
void check_main_signature (Sema *s, uint32_t idx);
void check_signature_types (Sema *s, uint32_t idx, int is_extern);
void check_export_fn (Sema *s, uint32_t idx);
void check_export_decls (Sema *s);

void decl_class_methods (Sema *s, uint32_t idx);
void sema_prepare_class_methods (Sema *s);
int class_method_sig_equal (Sema *s, uint32_t a, uint32_t b);
TypeId class_parent_of (TypeId cls);
void check_class_methods (Sema *s, uint32_t idx);
void sema_add_inherited_destroys (Sema *s);
uint32_t class_decl_node (Sema *s, TypeId cls);
uint32_t class_method_node_at (Sema *s, TypeId cls, const char *name, uint16_t len, uint32_t after);
void mark_read (Sema *s, uint32_t idx);
uint32_t class_op_node (Sema *s, TypeId cls, uint8_t op);
int self_return_decl (Sema *s, uint32_t fn_idx, TypeId owner);
int unary_canon (uint8_t op);
int method_returns_self (Sema *s);
uint32_t make_self_id (Sema *s, uint32_t use);
TypeId check_super_expr (Sema *s, uint32_t idx);
TypeId check_super_call (Sema *s, uint32_t idx);
void maybe_inject_base_init (Sema *s, uint32_t fn_idx);
int stmt_guarantees (Sema *s, uint32_t idx, int super_mode);
int stmt_may_repeat_super (Sema *s, uint32_t idx);
void check_destroy_self (Sema *s, uint32_t fn_idx, TypeId owner);

TypeId sema_op_call (Sema *s, uint32_t idx, uint32_t receiver, uint32_t args, uint32_t method);
int receiver_is_const (TypeId type);
void reject_const_receiver (Sema *s, uint32_t use, TypeId type, const char *what);
TypeId sema_class_operator (Sema *s, uint32_t idx, uint32_t args, uint8_t op, int *handled);
TypeId sema_class_reverse (Sema *s, uint32_t idx, uint8_t op, int *handled);
int check_op_instance_types (Sema *s, uint32_t fn_idx, TypeId owner);
TypeId sema_truth_value (Sema *s, uint32_t idx, TypeId type);
void check_op_visibility (Sema *s, uint32_t method, uint32_t use);
void maybe_copy_init (Sema *s, uint32_t idx);
uint32_t class_init_node (Sema *s, TypeId cls);
uint32_t class_destroy_node (Sema *s, TypeId cls);
void check_defer (Sema *s, uint32_t idx, int top);
void check_drop (Sema *s, uint32_t idx);
void check_reset (Sema *s, uint32_t idx);
uint32_t class_fn_has_self (Sema *s, uint32_t fn_idx);
int reject_special_call (Sema *s, uint32_t use, uint32_t sym);
void check_ctor_args (Sema *s, uint32_t call, uint32_t init);
TypeId check_ctor_call (Sema *s, uint32_t idx, TypeId cls);
TypeId check_method_call (Sema *s, uint32_t idx, int *handled);
void check_method_visibility (Sema *s, uint32_t sym, uint32_t use);

void agg_declare (Sema *s, uint32_t sym_idx, uint32_t decl_idx);
void agg_init_all (Sema *s, uint32_t sym_idx);
void agg_untrack (Sema *s, uint32_t sym_idx);
void agg_untrack_root (Sema *s, uint32_t access);
void agg_member_read (Sema *s, uint32_t access);
void agg_store (Sema *s, uint32_t lvalue, uint32_t node);
void agg_whole_read (Sema *s, uint32_t sym_idx);
void sema_clear_pending (Sema *s);
void sema_load_flags (Sema *s, uint8_t *src, uint32_t mark);
void sema_pop_places (Sema *s, uint32_t sym_idx, Symbol *sym);

#endif
