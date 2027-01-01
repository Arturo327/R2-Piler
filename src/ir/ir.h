#ifndef IR_H
#define IR_H

#include <stdint.h>

#include "arena/arena.h"
#include "parser/ast.h"
#include "sema/sema.h"

#define INIT_FN_NAME "__r2_init"
#define NO_REG 0xFFFFFFFF
#define NO_LABEL 0xFFFFFFFF

enum {
	IR_ORIGIN_NONE = 0,
	IR_ORIGIN_DEFER_ANCHOR,
	IR_ORIGIN_DEFER_CLONE,
	IR_ORIGIN_DYN_DESTROY,
	IR_ORIGIN_RESET_DESTROY,
	IR_ORIGIN_RESET_INIT,
	IR_ORIGIN_LIFECYCLE_TARGET,
	IR_ORIGIN_BASE_DESTROY
};

enum {
	IR_EFFECT_ESCAPE = 0,
	IR_EFFECT_NONE,
	IR_EFFECT_RELEASED,
	IR_EFFECT_DROPPED,
	IR_EFFECT_REINIT,
	IR_EFFECT_MAYBE_RELEASED
};

enum {
	IR_RET_NONE = 0,
	IR_RET_RELEASE,
	IR_RET_DELETE,
	IR_RET_DROP
};

enum {
	IR_PARAM_ANNOTATED = 1,
	IR_PARAM_CELL = 2,
	IR_PARAM_WARNED = 4,
	IR_PARAM_WARNED2 = 8,
	IR_PARAM_OWN_FN = 16
};

typedef enum {
	IR_NOP = 0,
	IR_CONST, IR_PARAM,
	IR_LD_GLOBAL, IR_STR_GLOBAL,
	IR_ADDR_LOCAL, IR_ADDR_GLOBAL, IR_LD_PTR, IR_STR_PTR, IR_STR_LIT,
	IR_LD_LOCAL, IR_STR_LOCAL, IR_FN_ADDR,
	IR_MOVE, IR_EXTEND, IR_CVT, IR_SELECT,
	IR_ADD, IR_SUB, IR_MUL, IR_DIV, IR_MOD,
	IR_AND_A, IR_OR_A, IR_XOR, IR_RS, IR_LS,
	IR_NEG, IR_NOT_A, IR_NOT_L,
	IR_EQ, IR_NE, IR_GT, IR_GE, IR_LT, IR_LE,
	IR_LABEL, IR_JMP, IR_JZ, IR_JNZ, IR_JMP_TBL,
	IR_ARG, IR_CALL, IR_CALL_IND, IR_RET, IR_RETHI,
	IR_COUNT
} IROp;

_Static_assert(IR_COUNT <= 256, "IRInstr.op is uint8_t");

typedef struct IRInstr {
	union {
		int64_t imm64;
		uint32_t target;
		uint32_t cond;
	};

	uint32_t dst;
	uint32_t src1;
	uint32_t src2;
	uint16_t argc;

	uint8_t op;
	TypeId data_type;
	uint16_t line;
	uint16_t col;
} IRInstr;

_Static_assert(sizeof(IRInstr) == 32, "IRInstr must stay 32 bytes");

typedef struct IRCallSnap {
	uint32_t k;
	uint32_t off;
	uint32_t n;
} IRCallSnap;

typedef struct IRPreDefer {
	const char *sym;
	uint32_t arm_global;
	uint8_t slot;
	uint8_t releases;
} IRPreDefer;

typedef struct IRFn {
	char *name;
	char *sym;
	const char *ret_release;
	const char **ret_releases;
	const char **ret_pre_releases;
	IRPreDefer *pre_defers;
	uint32_t pre_defer_count;
	TypeId *reg_types;
	uint8_t *addressed;
	uint8_t *reg_bits;

	uint64_t *gtouch;

	uint32_t start;
	uint32_t count;

	uint32_t reg_count;
	uint32_t reg_cap;
	uint32_t addressed_cap;
	const char **reg_names;
	uint16_t *reg_name_lens;
	IRCallSnap *fnptr_entries;
	uint32_t fnptr_entry_n;
	uint32_t *fnptr_pool;
	uint8_t fnptr_done;
	uint8_t fnptr_ready;
	uint32_t param_count;
	uint32_t decl;
	uint32_t destroy_sym;
	uint32_t sret;
	uint32_t effect_count;

	uint8_t *param_effects;
	uint8_t *param_annot;
	const char **param_releases;
	uint8_t *param_cell;
	TypeId *param_cell_type;
	const char **param_cell_release;
	uint8_t *param_pointee_written;
	uint8_t *param_inferred;
	uint8_t *param_pointee_inferred;
	uint8_t *ret_cell;
	const char **ret_cell_release;
	uint32_t ret_elem_count;
	uint8_t *ret_elem_slot;
	int64_t *ret_elem_off;
	TypeId *ret_elem_type;
	uint32_t *ret_elem_destroy;
	const char **ret_elem_release;
	uint32_t field_rec_count;
	uint8_t *field_rec_kind;
	uint32_t *field_rec_slot;
	int64_t *field_rec_off;
	TypeId *field_rec_type;
	const char **field_rec_release;
	uint32_t *field_rec_destroy;
	uint8_t *ret_effects;
	uint32_t *ret_destroy_syms;
	uint8_t *ret_may_null;
	uint8_t ret_effect;
	uint16_t ret_alias_arg;
	uint16_t hoist_escape_arg;
	uint32_t hoist_pred;
	const char *hoist_release_sym;
	uint8_t ret_alias_valid;
	uint8_t hoist_escape_valid;
	uint8_t hoist_valid;
	uint8_t ret_count;
	uint8_t *ret_annot;
	uint8_t vararg_effect;
	uint8_t has_vararg_effect;
	uint8_t has_effects;

	uint16_t len;
	uint16_t line;
	TypeId ret_type;
	uint8_t is_extern;
	uint8_t is_pub;
	uint8_t is_weak;
	uint8_t is_destroy;
	uint8_t is_syn;
	uint8_t no_tail;
} IRFn;

typedef enum {
	MAIN_NONE = 0,
	MAIN_ARGC32,
	MAIN_ARGC64,
	MAIN_ARGV32,
	MAIN_ARGV64,
	MAIN_SLICE
} MainStyle;

enum {
	IR_INIT_NUM = 0,
	IR_INIT_STR = 1,
	IR_INIT_ADDR = 2,
	IR_INIT_IMAGE = 3,
	IR_INIT_FN = 4,
	IR_INIT_TABLE = 5
};

typedef struct IRGlobal {
	char *name;
	char *sym;
	const char *release_sym;
	int64_t init;
	uint16_t len;
	uint16_t table_count;
	TypeId type;
	uint8_t has_init;
	uint8_t written;
	uint8_t init_kind;
	uint8_t is_extern;
	uint8_t is_pub;
	uint8_t is_const;
	uint8_t owns_heap;
	uint32_t init_ref;
	uint8_t *image;
	uint32_t *table;
} IRGlobal;

typedef struct IRString {
	char *data;
	uint32_t len;
} IRString;

typedef struct IRJumpTable {
	uint32_t *labels;
	uint32_t count;
} IRJumpTable;

typedef struct TempSlot {
	uint32_t reg;
	TypeId type;
	uint8_t busy;
} TempSlot;

enum {
	DW_VAR_PARAM = 0,
	DW_VAR_LOCAL,
	DW_VAR_GLOBAL
};

typedef struct IRDVar {
	char *name;
	uint16_t len;
	uint16_t line;
	uint16_t col;
	uint16_t file;
	TypeId type;
	uint32_t sym;
	uint32_t reg;
	uint32_t global;
	uint32_t fn;
	uint32_t start;
	uint32_t end;
	uint32_t scope;
	uint32_t decl;
	uint16_t param_idx;
	uint8_t kind;
} IRDVar;

typedef struct IRDInline {
	uint32_t caller;
	uint32_t callee;
	uint32_t start;
	uint32_t end;
	uint16_t line;
	uint16_t col;
	uint16_t file;
} IRDInline;

typedef struct IRScope {
	uint32_t fn;
	uint32_t start;
	uint32_t end;
	uint32_t parent;
} IRScope;

typedef struct IRVarDecl {
	uint32_t sym;
	uint32_t scope;
	uint32_t instr;
} IRVarDecl;

typedef struct IRDRet {
	uint32_t fn;
	TypeId *types;
	uint16_t count;
} IRDRet;

typedef struct IRDebug {
	IRDVar *vars;
	uint32_t var_count;
	uint32_t var_cap;
	const char **files;
	uint32_t file_count;
	uint32_t file_cap;
	IRDInline *inlines;
	uint32_t inline_count;
	uint32_t inline_cap;
	IRScope *scopes;
	uint32_t scope_count;
	uint32_t scope_cap;
	IRVarDecl *vdecls;
	uint32_t vdecl_count;
	uint32_t vdecl_cap;
	IRDRet *rets;
	uint32_t ret_count;
	uint32_t ret_cap;
} IRDebug;

typedef struct IRLoop {
	uint32_t break_label;
	uint32_t cont_label;
	uint32_t defer_depth;
} IRLoop;

typedef struct IRDefer {
	uint32_t fn;
	uint32_t body_start;
	uint32_t body_count;
	uint32_t node;
	uint32_t var_reg;
	uint32_t syn_fn;
	const char *var_name;
	const char *direct_release;
	TypeId var_type;
	uint16_t var_len;
	uint16_t line;
	uint16_t col;
	uint32_t ret_slot;
	uint8_t smart;
	uint8_t cell_target;
	uint8_t var_space;
	int64_t var_off;
	uint8_t returns_value;
	uint8_t ret_owned_seen;
	uint8_t ret_borrowed_seen;
	uint8_t body_releases;
	uint8_t body_drops;
	uint8_t body_escapes;
	uint8_t warned;
	uint8_t fired;
	uint8_t snap_seen;
	uint8_t conditional;
	uint8_t early_exec;
	uint8_t new_pre;
	uint32_t arm_global;
	uint32_t snap_id;
	uint32_t count_reg;
} IRDefer;

typedef struct IR {
	IRInstr *instrs;
	uint32_t instr_count;
	uint32_t instr_cap;

	IRFn *fns;
	uint32_t fn_count;
	uint32_t fn_cap;

	IRGlobal *globals;
	uint32_t global_count;
	uint32_t global_cap;

	IRString *strings;
	uint32_t string_count;
	uint32_t string_cap;

	IRJumpTable *jtables;
	uint32_t jtable_count;
	uint32_t jtable_cap;

	uint32_t *string_tab;
	uint32_t string_tab_cap;

	uint32_t init_fn;
	uint32_t fn_malloc;
	uint32_t fn_free;
	uint32_t alloc_sym;
	uint32_t dealloc_sym;
	const char *alloc_link;
	const char *dealloc_link;
	uint32_t alloc_fn;
	uint32_t dealloc_fn;

	uint32_t *init_deps;
	uint32_t init_dep_count;
	uint32_t *destroy_deps;
	uint32_t destroy_dep_count;
	uint32_t destroy_globs_point;

	uint32_t *init_order;
	uint32_t init_order_count;

	uint32_t *statics;
	uint32_t static_count;

	uint32_t reg_count;
	uint32_t label_count;
	uint16_t cur_line;
	uint16_t cur_col;
	uint8_t dwarf;
	uint32_t cur_scope;

	IRLoop *loops;
	uint32_t loop_count;
	uint32_t loop_cap;

	IRDefer *defers;
	uint32_t defer_count;
	uint32_t defer_cap;
	uint32_t *defer_stack;
	uint32_t defer_depth;
	uint32_t defer_stack_cap;
	uint32_t destroy_fn;
	uint32_t destroy_all_fn;
	uint32_t destroy_done_global;
	uint32_t cur_fn;
#define DESTROY_GUARD_INSTRS 8u
	uint8_t defer_expanded;

	uint8_t *origins;
	uint32_t *origin_ids;
	uint32_t origin_cap;

	TypeId *reg_types;
	uint32_t reg_type_cap;

	uint8_t *addressed;
	uint32_t addressed_cap;

	uint8_t use_select;
	uint8_t no_tail;
	uint8_t scalarize;
	uint8_t init_dirty;
	uint8_t main_style;
	uint32_t sret;
	uint32_t nrvo;

	uint32_t *desc;
	uint32_t *desc_gen;
	uint32_t desc_epoch;
	uint32_t ret_node;
	uint32_t *type_vt;
	uint32_t type_vt_cap;

	TempSlot *temps;
	uint32_t temp_count;
	uint32_t temp_cap;

	Arena *arena;
	const char *mod;
	const char *target;
	const char *source;
	IRDebug debug;
	AST *ast;
	SymbolTable *symtab;
	GlobalRelease *global_releases;
	uint32_t global_release_count;
	TypeFx *type_fx;
	uint32_t type_fx_count;
} IR;

static inline int get_srcs (IRInstr *in, uint32_t *out[3])
{
	int n = 0;

	if (in->src1 != NO_REG) out[n++] = &in->src1;
	if (in->src2 != NO_REG) out[n++] = &in->src2;
	if (in->op == IR_SELECT) out[n++] = &in->cond;
	return n;
}

static inline int reg_addressed (IRFn *fn, uint32_t reg)
{
	return fn->addressed && reg < fn->reg_count && fn->addressed[reg];
}

static inline int same_rep (IRFn *fn, uint32_t a, uint32_t b)
{
	const Type *ta = types + fn->reg_types[a];
	const Type *tb = types + fn->reg_types[b];
	int fa = type_is_float(fn->reg_types[a]);
	int fb = type_is_float(fn->reg_types[b]);

	if (fa || fb) return fa && fb && ta->size == tb->size;
	return ta->size == tb->size && (ta->size == 8 || ta->sign == tb->sign);
}

extern const uint8_t is_deletable[IR_COUNT];

void ir_init (IR *ir, Arena *arena, Sema *sema, int use_select, const char *mod);
void ir_gen (IR *ir);
void debug_build (IR *ir, Sema *sema);
void dump_ir (IR *ir);
int64_t norm_val (uint64_t v, TypeId type);

#endif
