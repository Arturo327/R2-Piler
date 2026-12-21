#ifndef IR_INTERNAL_H
#define IR_INTERNAL_H

#include "ir/ir.h"

#define SROA_MAX_LEAVES 8

uint32_t push_fn (IR *ir, const IRFn *fn);
uint32_t push_instr_origin (IR *ir, const IRInstr *instr, uint8_t origin, uint32_t id);
uint32_t new_reg (IR *ir, TypeId type);
void ir_declare_vtables (IR *ir);
uint32_t ir_vtable_global (IR *ir, TypeId cls);
void ir_store_vptr (IR *ir, uint32_t addr, TypeId cls);
uint32_t ir_class_destroy_sym (IR *ir, TypeId cls);
int ir_make_dyn_destroy (IR *ir, uint32_t ptr, TypeId cls, uint8_t origin);
uint32_t gen_destroy_fn (IR *ir);
void expand_defer_anchors (IR *ir, int tracked);
void expand_edge_trampolines (IR *ir);

void debug_add_inline (IR *ir, const IRDInline *inl);
uint32_t debug_open_fn (IR *ir, uint32_t fn);
uint32_t debug_open_scope (IR *ir, uint32_t start);
void debug_close_scope (IR *ir, uint32_t end);
void debug_var_decl (IR *ir, uint32_t sym);
void debug_remap_fn (IR *ir, uint32_t fn, const uint32_t *map, uint32_t count);
uint32_t agg_root_sym (AST *ast, uint32_t idx);
uint32_t ret_off (IR *ir, uint32_t ret, uint32_t i);
int fn_uses_sret (IR *ir, uint32_t ret);
TypeId ret_buf_type (IR *ir, uint32_t ret);
uint32_t call_ret_node (IR *ir, ASTNode *call);
uint32_t call_ret_count (IR *ir, ASTNode *call);
TypeId call_ret_type (IR *ir, ASTNode *call, uint32_t i);
uint32_t call_ret_off (IR *ir, ASTNode *call, uint32_t i);
int call_uses_sret (IR *ir, ASTNode *call);
TypeId call_buf_type (IR *ir, ASTNode *call);
TypeId call_ret_abi (IR *ir, ASTNode *call);
uint32_t call_param_slots (IR *ir, ASTNode *call);
TypeId ret_slot_type (TypeId t);
uint32_t add_offset (IR *ir, uint32_t base, uint64_t off);
int const_tree (IR *ir, uint32_t idx);
uint8_t *const_image (IR *ir, uint32_t init, TypeId type);
int fuse_struct_init (IR *ir, uint32_t base, ASTNode *init, TypeId type);
uint32_t make_blob (IR *ir, const uint8_t *data, uint32_t len);
void gen_copy (IR *ir, uint32_t dst, uint32_t src, TypeId type);
void gen_zero_range (IR *ir, uint32_t base, uint64_t size);
void zero_fill (IR *ir, uint32_t base, uint32_t from, uint32_t count, TypeId elem);
void gen_multi_assign (IR *ir, ASTNode *n);
int struct_is_small (TypeId type);
int type_has_bitfield (TypeId type);

uint32_t struct_eightbytes (TypeId type);
void pack_struct (IR *ir, uint32_t addr, TypeId type, uint32_t *out);
void unpack_struct (IR *ir, uint32_t addr, TypeId type, const uint32_t *in);
uint32_t make_rethi (IR *ir);
void make_ret2 (IR *ir, uint32_t lo, uint32_t hi, TypeId type);

void ir_scan_structs (IR *ir);
void make_arg_dec (IR *ir, uint32_t dst, uint32_t idx, TypeId type);
void declare_globals (IR *ir);
uint32_t ir_declare_scratch_global (IR *ir, const char *name);
void make_arg (IR *ir, uint32_t val, uint32_t idx);
void make_const_into (IR *ir, uint32_t dst, int64_t val, TypeId type);
uint32_t make_const (IR *ir, int64_t val, TypeId type);
uint32_t make_ld_global (IR *ir, uint32_t idx, TypeId type);
void make_str_global (IR *ir, uint32_t idx, uint32_t val, TypeId type);
void make_addr_local (IR *ir, uint32_t dst, uint32_t var, TypeId type);
void make_addr_global (IR *ir, uint32_t dst, uint32_t global, TypeId type);
uint32_t make_ld_ptr (IR *ir, uint32_t ptr, TypeId type);
uint32_t make_ld_ptr_off (IR *ir, uint32_t ptr, uint64_t off, TypeId type);
void make_str_ptr (IR *ir, uint32_t ptr, uint32_t val, TypeId type);
uint32_t make_str_lit (IR *ir, ASTNode *n);
uint32_t make_str_bytes (IR *ir, const char *data, uint32_t len, TypeId type);
uint32_t make_call (IR *ir, uint32_t idx, uint16_t argc, TypeId ret_type);
uint32_t make_call_ind (IR *ir, uint32_t callee, TypeId sig, uint16_t argc, TypeId ret_type);
uint32_t make_fn_addr (IR *ir, uint32_t fn_idx, TypeId type);
void make_move (IR *ir, uint32_t dst, uint32_t src, TypeId type);
uint32_t make_op (IR *ir, uint8_t op, uint32_t a, uint32_t b, TypeId type);
void make_jump (IR *ir, uint8_t op, uint32_t cond, uint32_t label);
void make_jump_table (IR *ir, uint32_t idx, const uint32_t *labels, uint32_t count);
void make_label (IR *ir, uint32_t label);
void make_ret (IR *ir, uint32_t val, TypeId type);
void make_select (IR *ir, IRInstr *instr);

uint32_t gen_expr (IR *ir, ASTNode *n);
void gen_var_dec (IR *ir, ASTNode *n);
void gen_jump_if (IR *ir, ASTNode *n, uint32_t label, int when);
void gen_array_init (IR *ir, uint32_t base, uint32_t init_idx, TypeId arr, int zero);
void gen_struct_into (IR *ir, uint32_t dst, uint32_t expr, TypeId type, int fresh);
void gen_struct_init (IR *ir, uint32_t base, ASTNode *init, TypeId type);
uint32_t gen_slice_desc (IR *ir, uint32_t dst, ASTNode *val, TypeId type);
int destroy_has_self (IR *ir, uint32_t sym);
uint32_t ir_libc_fn (IR *ir, int is_free);
void ir_resolve_allocator (IR *ir);
uint32_t gen_new (IR *ir, ASTNode *n);
uint32_t gen_new_ctor (IR *ir, ASTNode *n);
uint32_t gen_new_desc (IR *ir, ASTNode *n);
void gen_delete (IR *ir, ASTNode *n);
uint32_t local_storage_addr (IR *ir, Symbol *s, TypeId type);
int gen_select (IR *ir, ASTNode *n);
void gen_inc_dec (IR *ir, ASTNode *n);

uint32_t gen_addr (IR *ir, ASTNode *n);
uint32_t gen_deref (IR *ir, ASTNode *n);
uint32_t gen_index_addr (IR *ir, ASTNode *n);
uint32_t gen_array_addr (IR *ir, ASTNode *n);
uint32_t gen_field_addr (IR *ir, ASTNode *n);
uint32_t gen_field (IR *ir, ASTNode *n);
uint32_t slice_dim_reg (IR *ir, ASTNode *n, int dim, TypeId type);
uint32_t read_reg (IR *ir, uint32_t reg, TypeId type);
uint32_t gen_lvalue_addr (IR *ir, ASTNode *lhs);
uint32_t ptr_scale (IR *ir, uint32_t val, TypeId ptr_type, int up);
uint32_t new_struct_temp (IR *ir, TypeId type);
uint32_t bitfield_extract (IR *ir, uint32_t raw, const StructField *f);
uint32_t gen_class_equal (IR *ir, uint32_t a, uint32_t b, TypeId type);
uint32_t gen_bitfield_store (IR *ir, uint32_t addr, const StructField *f, uint32_t value);
uint32_t gen_call (IR *ir, ASTNode *n, uint32_t dest);
uint32_t gen_ctor_call (IR *ir, ASTNode *n, uint32_t dst);
uint32_t gen_call_desc (IR *ir, ASTNode *n);
uint32_t gen_call_value (IR *ir, ASTNode *n);
uint32_t gen_assign (IR *ir, ASTNode *n);
void store_var (IR *ir, Symbol *s, uint32_t val);

#endif
