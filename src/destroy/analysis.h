#ifndef DESTROY_ANALYSIS_H
#define DESTROY_ANALYSIS_H

#include "destroy/destroy.h"
#include "ir/cfg.h"
#include "ir/internal.h"

#include <stdlib.h>
#include <string.h>

#define ALIAS_SRET (-2)
#define CELL_CAP 64u
#define FIELD_REC_CAP 64u
#define FREC_TRANSFER 1
#define FREC_RELEASE 2
#define INDIRECT_CAP 16u
#define DYN_SLOT_CAP 32u
#define STATE_CAP (64ull << 20)

#define RET_UNSET (-1)
#define RET_NONE (-2)
#define RET_CONFLICT (-3)

typedef struct Repr {
	int32_t prov;
	int32_t derived;
	int32_t alias;
	int32_t load_root;
	int64_t alias_off;
	int64_t load_off;
	int64_t const_val;
	int32_t class_ret;
	int32_t gref;
	int32_t origin;
	int32_t fn_of;
	int32_t pre_head;
	uint8_t is_const;
	uint8_t dead;
	uint8_t may_dead;
	uint8_t from_call;
	uint8_t cast_loss;
	uint8_t dyn_off;
	uint8_t addr_global;
} Repr;

typedef struct DynSlot {
	uint32_t root;
	uint32_t key_reg;
	uint32_t key_def;
	uint32_t birth;
	int32_t ident;
	TypeId type;
} DynSlot;

typedef struct DynKey {
	uint32_t root;
	uint32_t key_reg;
	uint32_t key_def;
} DynKey;

#define DYN_KEY_GLOBAL 0xa5a5a5a5u

typedef struct Cell {
	uint32_t root;
	int64_t off;
	uint32_t ident;
	uint32_t use_k;
	uint32_t birth;
	uint32_t src_root;
	uint8_t dead;
	uint8_t space;
	uint8_t param;
	uint8_t borrowed;
	int32_t borrowed_slot;
} Cell;

typedef struct Pending {
	uint32_t slot;
	uint32_t val;
} Pending;

typedef struct RowSpec {
	int32_t id;
	uint32_t reg;
	int64_t off;
	uint32_t point;
	uint32_t use_k;
	uint32_t guard;
	uint8_t cell;
	uint8_t before;
	uint8_t space;
	uint8_t edge;
	uint8_t force;
	uint8_t owns;
	uint8_t sticky;
	int dropped;
} RowSpec;

typedef struct EdgePoint {
	uint32_t hi;
	uint32_t point;
	uint8_t before;
} EdgePoint;

typedef struct FieldSite {
	uint32_t k;
	uint32_t root;
	int64_t off;
	int32_t id;
	uint8_t space;
} FieldSite;

typedef struct CellRef {
	uint32_t root;
	int32_t id;
	uint32_t reg;
	int64_t off;
	uint32_t k;
	uint8_t space;
	uint8_t cell;
	uint8_t was_escaped;
	int local;
} CellRef;

typedef struct RowKey {
	uint32_t fn;
	uint32_t ident;
	uint32_t point;
	uint32_t defer;
	uint8_t mode;
	uint8_t before;
	uint8_t used;
} RowKey;

#define ROW_KEY_FULL 0
#define ROW_KEY_TRIPLE 1
#define ROW_KEY_BLOCK 2

typedef struct RetSpec {
	uint32_t root;
	int64_t off;
	uint32_t k;
	uint32_t idx;
	uint32_t sym;
	const char *release;
	int init;
	uint8_t may_null;
	uint8_t concrete;
	TypeId type;
} RetSpec;

typedef struct RetCtx {
	IRFn *fn;
	IRInstr *in;
	uint32_t ret;
	uint32_t i;
	uint32_t sret_reg;
	uint32_t k;
	uint32_t sym;
	const char *release;
	int init;
	uint8_t concrete;
	TypeId type;
} RetCtx;

typedef struct EffectSpec {
	uint32_t reg;
	uint32_t sym;
	uint32_t k;
	IRFn *callee;
	uint8_t eff;
	int cells;
} EffectSpec;

typedef struct SlotMapEntry {
	uint32_t key;
	int32_t *vals;
	uint32_t cap;
} SlotMapEntry;

typedef struct SlotMap {
	SlotMapEntry *tab;
	uint32_t cap;
	uint32_t n;
} SlotMap;

typedef struct StateView {
	Repr *regs;
	uint32_t *use;
	int32_t *roots;
	Cell *cells;
	uint32_t ncell;
} StateView;

typedef struct FieldRecSpec {
	uint8_t kind;
	uint32_t slot;
	int64_t off;
	TypeId type;
	const char *release;
	uint32_t destroy;
} FieldRecSpec;

typedef struct BlockState {
	Repr *in;
	Repr *out;
	uint32_t *in_use;
	uint32_t *out_use;
	int32_t *in_root;
	int32_t *out_root;
	Cell *in_cells;
	Cell *out_cells;
	uint32_t in_ncell;
	uint32_t out_ncell;
	Repr *exit_regs;
	Cell *exit_cells;
	uint32_t exit_ncell;
	uint8_t in_final;
} BlockState;

typedef struct SummaryState {
	int32_t *param_ids;
	int32_t *param_pointee_ids;
	int32_t *ret_ids;
	uint8_t *ret_borrowed;
	uint8_t *ret_may_null;
	int32_t *ret_pointee_ids;
	int64_t *ret_list;
	uint32_t ret_list_n;
	uint32_t ret_list_cap;
	int64_t *ret_plist;
	uint32_t ret_plist_n;
	uint32_t ret_plist_cap;
	uint32_t *ret_dsym;
	uint8_t *ret_dsym_state;
	uint32_t *ret_offs;
	uint32_t ret_n;
	int32_t last_ret_class;
	int32_t last_pre_head;
	uint32_t frec_n;
	uint8_t frec_kind[FIELD_REC_CAP];
	uint32_t frec_slot[FIELD_REC_CAP];
	int64_t frec_off[FIELD_REC_CAP];
	TypeId frec_type[FIELD_REC_CAP];
	const char *frec_release[FIELD_REC_CAP];
	uint32_t frec_destroy[FIELD_REC_CAP];
	uint32_t relem_n;
	uint8_t relem_slot[FIELD_REC_CAP];
	int64_t relem_off[FIELD_REC_CAP];
	TypeId relem_type[FIELD_REC_CAP];
	uint32_t relem_destroy[FIELD_REC_CAP];
	const char *relem_release[FIELD_REC_CAP];
} SummaryState;

typedef struct FnState {
	Destroyer *d;
	IR *ir;
	IRFn *fn;
	Arena scratch;
	Arena *root_arena;
	Cfg cfg;
	BlockState *bs;
	uint32_t fidx;
	uint32_t start;
	uint32_t count;
	uint32_t nn;
	uint32_t bstart;
	uint32_t bend;
	uint32_t block_n;
	uint32_t *pred_start;
	uint32_t *preds;
	uint32_t *block_of;
	uint32_t *def_start;
	uint32_t *def_list;
	uint32_t *use_start;
	uint32_t *use_list;
	int32_t *load_pos;
	uint8_t *seen;
	uint32_t *stk;
	uint8_t *processed;
	Repr *regs;
	uint32_t *use_k;
	int32_t *root_init;
	int32_t *root_ids;
	int32_t *root_site;
	int32_t *child_head;
	int32_t *child_next;
	int32_t *child_prev;
	uint32_t child_cap;
	int32_t *heap_at;
	Cell *cells;
	uint32_t ncell;
	Pending *args;
	uint32_t arg_n;
	uint8_t ret_class;
	int record;
	int in_defer_body;
	int summary;
	int in_args;
	const char **reg_names;
	uint16_t *reg_name_lens;
	uint32_t *param_regs;
	uint32_t param_n;
	SummaryState sum;
	SlotMap cell_ids;
	SlotMap elem_ids;
	uint8_t elem_any;
	int32_t *field_ids;
	uint32_t *field_roots;
	int64_t *field_offs;
	uint32_t field_cap;
	FieldSite *field_site;
	uint32_t field_site_n;
	uint32_t field_site_cap;
	int32_t *dyn_ids;
	uint8_t *dyn_state;
	DynSlot *dyn_slots;
	uint32_t dyn_slot_n;
	uint32_t elem_stride;
	SlotMap pcell_ids;
	uint32_t ret_stride;
	uint32_t *defer_list;
	uint32_t defer_n;
	int32_t *defer_at;
	int32_t *defer_id_at;
	int32_t *snap_ident;
	uint32_t *snap_gen;
	uint32_t *root_gen;
	uint8_t *snap_done;
	Repr **snap_regs;
	uint32_t **snap_use;
	int32_t **snap_roots;
	Cell **snap_cells;
	uint32_t *snap_ncell;
	uint8_t *reg_opaque;
	uint32_t *reg_n;
	uint32_t *reg_set;
	uint32_t *slot_set;
	uint32_t *slot_n;
	uint8_t *slot_opaque;
	uint8_t *slot_stale;
	IRCallSnap *call_entries;
	uint32_t call_entry_n;
	uint32_t *call_pool;
	int call_ready;
	uint32_t insert_mark;
	uint32_t ident_mark;
	RowKey *row_hash;
	uint32_t row_hash_cap;
	uint32_t row_hash_n;
	int row_hash_dirty;
} FnState;

typedef struct IdentVol {
	uint8_t escaped;
	uint8_t released;
	uint8_t dropped;
	uint8_t warned;
	uint8_t unproven;
	uint8_t exit_scheduled;
	uint8_t returned;
	uint8_t may_null;
	uint8_t may_released;
	uint8_t pointee_owned;
	uint8_t in_container;
	uint8_t escape_why;
} IdentVol;

void *alloc_bytes (IR *ir, uint64_t n);
int32_t *alloc_minus1 (IR *ir, uint32_t n);
int32_t slotmap_get (SlotMap *m, uint32_t key, uint32_t slot);
void slotmap_set (FnState *st, SlotMap *m, uint32_t key, uint32_t slot, int32_t val);
uint32_t list_next_after (uint32_t *starts, uint32_t *list, uint32_t reg, uint32_t from);;
void build_load_pos (FnState *st);
void repr_clear (Repr *r);
int repr_eq (const Repr *a, const Repr *b);
void destroy_init_state (FnState *st, Repr *regs, uint32_t *use, int32_t *roots);
int fn_runs_once (IR *ir, uint32_t f);
int has_other_holder (FnState *st, int32_t id, uint32_t excl);
int reg_used_after (FnState *st, uint32_t r, uint32_t k);
void dyn_invalidate_call (FnState *st);
int has_holder (FnState *st, int32_t id);
int holder_live_after (FnState *st, int32_t id, uint32_t excl, uint32_t k);
int32_t new_ident (FnState *st, uint8_t kind, uint32_t k, uint32_t root);
static inline int unused_own_param (FnState *st, int32_t id)
{
	Ident *p = st->d->idents + id;

	return p->kind == IDENT_PARAM && p->owned && p->last_use <= p->birth;
}
int fn_class_param_slot (IR *ir, IRFn *fn, uint32_t slot, TypeId *type, uint32_t *n8);
int32_t class_value_ident (FnState *st, uint32_t reg);
void touch_ident (FnState *st, int32_t id, uint32_t k);
IdentVol *ident_vol_snap (FnState *st, uint32_t *n);
void ident_vol_restore (FnState *st, IdentVol *snap, uint32_t n);
void touch_root (FnState *st, uint32_t root, uint32_t k);
void close_temp_slot (FnState *st, uint32_t root, uint32_t k);
void escape_root (FnState *st, uint32_t root);
void escape_ident (Destroyer *d, int32_t id, uint8_t why);
void escape_repr (FnState *st, Repr *r, int32_t *roots);
void escape_arg (FnState *st, Repr *r, int cells, uint32_t reg);
int32_t value_ident (FnState *st, uint32_t reg);
int32_t global_ident (FnState *st, uint32_t g, uint32_t k);
const char *local_name (FnState *st, uint32_t reg, uint16_t *len);
void setup_reg_names (FnState *st);
const char *ident_name (FnState *st, int32_t id, uint16_t *len);
int is_cell_root (FnState *st, uint32_t root);
int reg_agg_addr (FnState *st, uint32_t root);
int cell_space (FnState *st, uint32_t root, int local);
uint32_t class_sym_of (Destroyer *d, TypeId t);
int type_ptr_compat (TypeId a, TypeId b);
uint32_t construct_sym (Destroyer *d, TypeId dest, uint32_t sym);
int32_t find_cell (FnState *st, uint32_t root, int64_t off, uint8_t space);
void add_row (FnState *st, RowSpec *r);
int plain_row_exists (FnState *st, RowSpec *r);
void set_alias_of (FnState *st, int32_t id, int32_t parent);
int32_t first_alias_child (FnState *st, int32_t id);
int32_t next_alias_child (FnState *st, int32_t id);
int has_live_alias (FnState *st, int32_t id);
int alias_exit_pending (FnState *st, int32_t id, uint32_t k);
int add_defer_rows (FnState *st, RowSpec *r, int *blocked);
void add_insert (FnState *st, RowSpec *dth);
void kill_reg (FnState *st, uint32_t reg, uint32_t k);
void kill_cell (FnState *st, uint32_t root, int64_t off, uint32_t k, uint8_t space);
void put_cell (FnState *st, CellRef *c);
int32_t param_slot_of (FnState *st, uint32_t reg);
void field_rec_add (FnState *st, FieldRecSpec *r);
TypeId field_type_at (FnState *st, uint32_t root, int64_t off);
TypeId cell_root_type (FnState *st, uint32_t root);
int block_in_cycle (FnState *st, uint32_t b);
void field_unlink (FnState *st, int32_t fid);
int add_defer_exec_row (FnState *st, int32_t id, uint32_t reg, uint32_t point, uint32_t idx);
void add_pre_only_row (FnState *st, int32_t id, uint32_t reg, uint32_t point);
const char *fn_ret_pre_release (IRFn *fn, uint32_t i);
void field_link (FnState *st, int32_t fid, uint32_t root, int64_t off, uint8_t space, TypeId ftype);
void record_transfer (FnState *st, uint32_t root, int64_t off, int32_t id);
int32_t last_def_before (FnState *st, uint32_t reg, uint32_t k);
int32_t release_param_slot (FnState *st, uint32_t root, int64_t off);
int32_t release_root_of (FnState *st, uint32_t reg, uint32_t k, int64_t *off);
void record_release (FnState *st, uint32_t reg, uint32_t k);
void record_rel_site (FnState *st, int32_t id, uint32_t k);
int32_t record_pre_release (FnState *st, int32_t id, const char *sym);
int32_t new_pre_defer_entry (Destroyer *d, const char *sym, uint32_t arm_global, int releases, TypeId val_type);
uint32_t slice_canon_root (FnState *st, uint32_t root);
int destroy_releases_field (FnState *st, TypeId root_type, int64_t off);
int32_t pointee_root (FnState *st, uint32_t reg, int64_t *off);
int32_t cell_at_value (FnState *st, uint32_t reg);
void track_param_pointee (FnState *st, int32_t slot, int32_t id);
int param_pointee_lazy (FnState *st, uint32_t root, int64_t off, uint32_t dst, uint32_t k);
int same_family_ident (FnState *st, int32_t a, int32_t b);
void death_point (FnState *st, uint32_t u, uint32_t *point, uint8_t *before);
void exit_death (FnState *st, RowSpec *r);
uint32_t death_point_of (FnState *st, uint32_t u, uint8_t *before);
void make_heap_ident (FnState *st, uint32_t reg, uint32_t k);
void root_stack_ident (FnState *st, uint32_t root, uint32_t sym, uint32_t k);
void make_elem_ident (FnState *st, uint32_t root, int64_t off, uint32_t sym, uint32_t k);
void make_field_ident (FnState *st, CellRef *c, uint32_t sym);
void field_forget (FnState *st, uint32_t root, int64_t off);
void make_stack_ident (FnState *st, uint32_t reg, uint32_t sym, uint32_t k);
void destroy_mark_dead (FnState *st, int32_t id);
void mark_live (FnState *st, int32_t id);
void purge_inserts (FnState *st, int32_t id);
void warn_stack_array (FnState *st, Repr *r, IRFn *callee, uint32_t k);
int row_hash_has_point (FnState *st, uint32_t point, int32_t id);
int row_hash_has_block (FnState *st, uint32_t b, int32_t id);
void global_diag (FnState *st, int32_t id, uint32_t k);
void global_by (Ident *p, IRFn *callee);
void release_elem_cells (FnState *st, Repr *r, uint32_t k);
void kill_grown_cells (FnState *st, int32_t root, uint32_t k);
void param_consume (FnState *st, uint32_t reg, IRFn *callee, uint32_t k);
void param_own (FnState *st, IRFn *fn, uint32_t reg, uint32_t slot, uint32_t k);
void apply_effect (FnState *st, EffectSpec *e);
void fire_drop_defers (FnState *st, int32_t id, uint32_t reg, uint32_t k, int owns);
void touch_reg (FnState *st, uint32_t reg, uint32_t k);
void touch_cell_addr (FnState *st, uint32_t reg, uint32_t k);
void copy_repr (FnState *st, uint32_t dst, uint32_t src, uint32_t k, uint8_t op);
void handle_const (FnState *st, IRInstr *in, uint32_t k);
void handle_addr_local (FnState *st, IRInstr *in, uint32_t k);
void handle_global_read (FnState *st, IRInstr *in, uint32_t k);
void handle_store_global (FnState *st, IRInstr *in, uint32_t k);
void global_kill_row (FnState *st, int32_t gid, uint32_t target, uint32_t k);
int global_prev_held (FnState *st, int32_t prev, int32_t gid, uint32_t k);
int root_live_merge (FnState *st, uint32_t b, uint32_t root);
void handle_add_sub (FnState *st, IRInstr *in, uint32_t k);
void resolve_cell_root (FnState *st, IRInstr *in, CellRef *c, int write);
void handle_load (FnState *st, IRInstr *in, uint32_t k);
int repr_is_null (Repr *r, Repr *all, uint32_t nn);
int dyn_mark (FnState *st, int32_t root, int32_t id, uint32_t k);
int dyn_mark_class (FnState *st, int32_t root, int32_t tid, uint32_t k);
void dyn_taint (FnState *st, int32_t root);
void handle_store_ident (FnState *st, CellRef *c);
int32_t load_source_root (FnState *st, uint32_t reg, uint32_t k, int64_t *off);
void handle_store_copy (FnState *st, IRInstr *in, uint32_t k, int32_t root, int64_t off, uint8_t space);
void ret_track (FnState *st, uint32_t i, int32_t id, int is_value);
void ret_track_pointee (FnState *st, uint32_t i, int32_t id);
void handle_store (FnState *st, IRInstr *in, uint32_t k);
void handle_misc (FnState *st, IRInstr *in, uint32_t k);
void handle_rethi (FnState *st, IRInstr *in, uint32_t k);
void handle_ret (FnState *st, IRInstr *in, uint32_t k);
void handle_param (FnState *st, IRInstr *in, uint32_t k);
void handle_arg (FnState *st, IRInstr *in, uint32_t k);
uint32_t fn_ret_node (IR *ir, IRFn *fn);
TypeId fn_ret_type_at (IR *ir, IRFn *fn, uint32_t i);
uint32_t fn_ret_count (IR *ir, IRFn *fn);
void ret_heap (FnState *st, RetSpec *r);
void ret_cell (FnState *st, RetSpec *r);
void apply_one_ret (FnState *st, RetCtx *cx);
void scan_fnptrs (FnState *st);
int release_same (const char *a, const char *b);
void apply_call (FnState *st, IRInstr *in, uint32_t k);
void defer_cell_loc (FnState *st, IRDefer *df, uint32_t *root, int64_t *off, uint8_t *space);
void record_global_elem (FnState *st, int32_t gid, CellRef *c);
TypeId agg_type_at (TypeId t, int64_t off);
int32_t defer_snap_by_root (FnState *st, int32_t root);
int32_t defer_snap_by_reg (FnState *st, uint32_t reg);
int32_t defer_return_snap (FnState *st, uint32_t reg);
int defer_snap_id (FnState *st, int32_t id);
int entry_row_exists (FnState *st, uint32_t b, int32_t id);
int defer_home_reg (FnState *st, uint32_t reg);
int defer_ident_redefined (FnState *st, int32_t id, uint32_t from, uint32_t extra);
void analyze_instr (FnState *st, uint32_t k);
int reg_live_out (FnState *st, uint32_t b, uint32_t r);
int reach_use (FnState *st, uint32_t b, uint32_t skip, uint32_t root);
void block_exit (FnState *st, uint32_t b);
int holder_live_in (FnState *st, uint32_t b, int32_t id);
int pred_row_exists (FnState *st, int32_t id, uint32_t lo, uint32_t hi);
int pred_row_covers (FnState *st, int32_t id, uint32_t lo, uint32_t hi);
int defer_reg_dominates (FnState *st, IRDefer *df, uint32_t point, uint8_t before);
int edge_place_ok (FnState *st, uint32_t p, uint32_t b, uint8_t *before, uint32_t *point);
void entry_deaths (FnState *st, uint32_t b);
void ensure_block (FnState *st, uint32_t b);
int save_out (FnState *st, uint32_t b);
int merge_in (FnState *st, uint32_t b);
void run_block (FnState *st, uint32_t b);
void run_block_instrs (FnState *st, uint32_t b);
void solve_fn (FnState *st);
void record_fn (FnState *st);
void destroy_build_preds (FnState *st);
int alloc_states (FnState *st);
void setup_cfg_blocks (FnState *st);
void setup_live (FnState *st);
int fn_eligible (Destroyer *d, uint32_t f);
int analyze_body (Destroyer *d, uint32_t f, int summary);
int summarizable (Destroyer *d, uint32_t f);
void check_all_contracts (Destroyer *d);

#endif
