#ifndef DESTROY_H
#define DESTROY_H

#include "destroy/buf.h"
#include "ir/ir.h"
#include "sema/sema.h"

typedef enum {
	IDENT_HEAP = 0,
	IDENT_STACK,
	IDENT_PARAM,
	IDENT_GLOBAL
} IdentKind;

enum {
	ESC_WHY_NONE = 0,
	ESC_WHY_CAST,
	ESC_WHY_INDIRECT,
	ESC_WHY_SLICE,
	ESC_WHY_JOIN,
	ESC_WHY_DYNIDX,
	ESC_WHY_MAYBE
};

typedef struct Ident {
	uint32_t fn;
	uint32_t birth;
	uint32_t last_use;
	uint32_t last_fn;
	uint32_t destroy_sym;
	uint32_t root;
	int32_t alias_of;
	int32_t desc_root;
	uint32_t alias_gen;

	uint8_t kind;
	uint8_t owned;
	uint8_t inited;
	uint8_t dropped;
	uint8_t escaped;
	uint8_t released;
	uint8_t warned;
	uint8_t global;
	uint8_t is_const;
	uint8_t pub;
	uint8_t foreign;
	uint8_t multi;
	uint8_t stored;
	uint8_t module_end;
	uint8_t exit_scheduled;
	uint8_t defer_only;
	uint8_t unproven;

	const char *by;
	const char *release_sym;
	int32_t pre_release;
	const char *name;
	TypeId cell_type;
	uint16_t by_len;
	uint16_t name_len;
	uint16_t birth_line;
	uint16_t birth_col;
	uint8_t pointee_owned;
	uint8_t concrete;
	uint8_t borrowed;
	uint8_t returned;
	uint8_t may_released;
	uint8_t hoisted;
	uint8_t may_null;
	uint8_t container;
	uint8_t in_container;
	uint8_t escape_why;
	uint8_t dyn_destroy;
	uint8_t field_space;
	uint32_t home_reg;
	int32_t owner_id;
	int32_t field_next;
	int32_t field_child;
	int64_t field_off;
	TypeId field_type;
	uint32_t hoist_pred;
} Ident;

typedef struct Insertion {
	uint32_t fn;
	uint32_t point;
	uint32_t ident;
	uint32_t reg;
	uint32_t birth;
	int64_t off;

	uint8_t before;
	uint8_t cell;
	uint8_t global;
	uint8_t space;
	uint8_t edge;
	uint8_t skip_destroy;
	uint8_t sticky;
	uint8_t snap_owned;
	uint8_t snap_inited;
	uint32_t defer;
	uint32_t snap_destroy;
	const char *snap_release;
	uint32_t dyn_reg;
	TypeId dyn_type;
	uint8_t dyn_kill;
	uint32_t guard;
	uint8_t fields_only;
	uint8_t pre_only;
	uint8_t capture;
	uint8_t arm_write;
	uint32_t pre_idx;
	uint32_t arm_global;
	uint32_t arm_idx;
} Insertion;

typedef struct LoopGuard {
	uint32_t fn;
	uint32_t set_k;
	uint32_t reg;
} LoopGuard;

#define NO_DEFER 0xFFFFFFFFu

enum {
	DESTROY_TRACKED = 0,
	DESTROY_BLOCK = 1,
	DESTROY_DEFER_ONLY = 2
};

typedef struct GlobalElem {
	uint32_t global;
	int64_t off;
	int32_t ident;
} GlobalElem;

typedef struct RelSite {
	int32_t id;
	uint32_t block;
} RelSite;

typedef struct PreRelease {
	const char *sym;
	int32_t next;
	uint32_t arm_global;
	uint32_t guard_reg;
	TypeId val_type;
	uint8_t releases;
} PreRelease;

typedef struct Destroyer {
	IR *ir;
	Arena *root_arena;
	Sema *sema;
	Ident *idents;
	uint32_t ident_count;
	uint32_t ident_cap;
	GlobalElem *global_elems;
	uint32_t global_elem_count;
	uint32_t global_elem_cap;
	RelSite *rel_sites;
	uint32_t rel_site_count;
	uint32_t rel_site_cap;
	PreRelease *pre_releases;
	uint32_t pre_release_count;
	uint32_t pre_release_cap;
	Insertion *inserts;
	uint32_t insert_count;
	uint32_t insert_cap;
	int32_t *global_ids;
	int32_t *global_value;
	uint32_t global_count;
	uint32_t ret_stride_max;
	uint8_t *cap_warned;
	uint32_t cap_warned_n;
	uint8_t defer_mode;
	int diag_globals;
	int skip_record;
	int leak_report;
	int dump_destroy;
	int skip_summaries;
	int effects_computed;
	int slim_effects;
	int wl_cap_warned;
	int ident_cap_warned;
	int insert_cap_warned;
	uint8_t *ident_has_row;
	uint8_t *defer_has_row;
	uint8_t *ident_special_row;
	uint8_t *ident_has_alias;
	uint8_t *ident_chain_row;
	uint32_t *rel_index;
	uint32_t rel_index_cap;
	uint32_t rel_index_count;
	uint32_t *cls_destroy_cache;
	uint8_t *cls_destroy_seen;
	uint64_t *warn_keys;
	uint32_t warn_key_count;
	uint32_t warn_key_cap;
	LoopGuard *loop_guards;
	uint32_t loop_guard_count;
	uint32_t loop_guard_cap;
	uint8_t *defer_stack_used;
	uint32_t *defer_heads;
} Destroyer;

static inline int ident_owned (const Ident *id)
{
	return id->owned && !id->escaped && !id->released && !id->dropped;
}

static inline int ident_destroy (const Ident *id)
{
	return id->inited && (id->destroy_sym != NO_SYMBOL || id->dyn_destroy)
			&& !id->dropped && !id->escaped && !id->released;
}

static inline int ident_pointee (const Ident *id)
{
	return id->pointee_owned && !id->escaped && !id->released;
}

void init_destroyer (Destroyer *d, IR *ir, Sema *sema);
void clean_defer (Destroyer *d);
void run_destroyer (Destroyer *d);
void dump_destroy (Destroyer *d);

const char *defer_release_name (Destroyer *d, uint32_t idx);
char *defer_syn_name (Destroyer *d, uint32_t idx, IRDefer *df);
void compute_effects (Destroyer *d);
int any_param_annotated (Destroyer *d);
void summarize_effects (Destroyer *d);
void alloc_ident_table (Destroyer *d);
uint32_t class_destroy_sym (Destroyer *d, TypeId cls);
int analyze_summary (Destroyer *d, uint32_t f);
void analyze_all (Destroyer *d);
void insert_destroyers (Destroyer *d);
uint32_t destroy_fn_by_sym (Destroyer *d, const char *sym, uint32_t len);
void drop_empty_destroy (Destroyer *d);
uint32_t clone_jump_table (IR *ir, const IRInstr *in, const uint32_t *map, uint32_t map_count);

#endif
