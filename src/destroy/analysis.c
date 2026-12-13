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
	uint8_t is_const;
	uint8_t dead;
	uint8_t may_dead;
	uint8_t from_call;
	uint8_t cast_loss;
	uint8_t dyn_off;
} Repr;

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
} Cell;

typedef struct Pending {
	uint32_t slot;
	uint32_t val;
} Pending;

typedef struct Death {
	int32_t ident;
	uint32_t reg;
	int64_t off;
	uint32_t use_k;
	uint32_t at;
	uint8_t cell;
	uint8_t before;
	uint8_t owns;
	uint8_t space;
	uint8_t force;
} Death;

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
} BlockState;

typedef struct FnState {
	Destroyer *d;
	IR *ir;
	IRFn *fn;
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
	uint8_t *seen;
	uint32_t *stk;
	uint8_t *processed;
	Repr *regs;
	uint32_t *use_k;
	int32_t *root_init;
	int32_t *root_ids;
	int32_t *heap_at;
	Cell *cells;
	uint32_t ncell;
	Pending *args;
	uint32_t arg_n;
	uint8_t ret_class;
	int record;
	int summary;
	int in_args;
	int32_t *param_ids;
	uint32_t *param_regs;
	int32_t *param_pointee_ids;
	uint32_t param_n;
	int32_t *ret_ids;
	int32_t *ret_pointee_ids;
	int64_t *ret_list;
	uint32_t ret_list_n;
	uint32_t ret_list_cap;
	int64_t *ret_plist;
	uint32_t ret_plist_n;
	uint32_t ret_plist_cap;
	int32_t *cell_ids;
	int32_t *elem_ids;
	int32_t *field_ids;
	uint32_t *field_roots;
	int64_t *field_offs;
	uint32_t field_cap;
	int32_t *dyn_ids;
	uint8_t *dyn_state;
	uint32_t elem_stride;
	int32_t *pcell_ids;
	uint32_t pcell_stride;
	uint32_t frec_n;
	uint8_t frec_kind[FIELD_REC_CAP];
	uint32_t frec_slot[FIELD_REC_CAP];
	int64_t frec_off[FIELD_REC_CAP];
	TypeId frec_type[FIELD_REC_CAP];
	const char *frec_release[FIELD_REC_CAP];
	uint32_t frec_destroy[FIELD_REC_CAP];
	uint32_t *ret_offs;
	uint32_t ret_n;
	uint32_t ret_stride;
	int32_t last_ret_class;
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
	uint32_t *call_off;
	uint32_t *call_n;
	uint32_t *call_pool;
	int call_ready;
	uint32_t insert_mark;
	uint32_t ident_mark;
} FnState;

static void *alloc_bytes (IR *ir, uint64_t n)
{
	void *p = arena_alloc(ir->arena, n ? (size_t)n : 1);

	memset(p, 0, n ? (size_t)n : 1);
	return p;
}

static int32_t *alloc_minus1 (IR *ir, uint32_t n)
{
	int32_t *p = arena_alloc(ir->arena, sizeof(int32_t) * (n ? n : 1));

	for (uint32_t i = 0; i < n; i++) p[i] = -1;
	return p;
}

static void repr_clear (Repr *r)
{
	r->prov = -1;
	r->derived = -1;
	r->alias = -1;
	r->load_root = -1;
	r->alias_off = 0;
	r->load_off = 0;
	r->const_val = 0;
	r->class_ret = -1;
	r->gref = -1;
	r->origin = -1;
	r->fn_of = -1;
	r->is_const = 0;
	r->dead = 0;
	r->may_dead = 0;
	r->from_call = 0;
	r->cast_loss = 0;
	r->dyn_off = 0;
}

static int repr_eq (const Repr *a, const Repr *b)
{
	if (a->prov != b->prov || a->derived != b->derived || a->alias != b->alias)
		return 0;
	if (a->alias_off != b->alias_off || a->load_root != b->load_root)
		return 0;
	if (a->load_off != b->load_off || a->is_const != b->is_const) return 0;
	if (a->class_ret != b->class_ret || a->dead != b->dead) return 0;
	if (a->may_dead != b->may_dead || a->from_call != b->from_call) return 0;
	if (a->cast_loss != b->cast_loss) return 0;
	if (a->dyn_off != b->dyn_off) return 0;
	if (a->gref != b->gref) return 0;
	if (a->origin != b->origin || a->fn_of != b->fn_of) return 0;
	return !a->is_const || a->const_val == b->const_val;
}

static void init_state (FnState *st, Repr *regs, uint32_t *use, int32_t *roots)
{
	for (uint32_t i = 0; i < st->nn; i++) repr_clear(regs + i);
	memset(use, 0, sizeof(uint32_t) * st->nn);
	memset(roots, 0xFF, sizeof(int32_t) * st->nn);
}

static int fn_runs_once (IR *ir, uint32_t f)
{
	IRFn *fn = ir->fns + f;

	if (f == ir->init_fn) return 1;
	return fn->len == 4 && memcmp(fn->name, "main", 4) == 0;
}

static int has_other_holder (FnState *st, int32_t id, uint32_t excl)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (r == excl) continue;
		if (!st->regs[r].dead && (st->regs[r].prov == id || st->regs[r].derived == id))
			return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	return 0;
}

static int has_holder (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (!st->regs[r].dead && (st->regs[r].prov == id || st->regs[r].derived == id))
			return 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	return 0;
}

static int32_t new_ident (FnState *st, uint8_t kind, uint32_t k, uint32_t root)
{
	Destroyer *d = st->d;

	if (d->ident_count >= d->ident_cap) return -1;
	int32_t id = (int32_t)d->ident_count++;
	Ident *p = d->idents + id;

	memset(p, 0, sizeof(*p));
	p->alias_of = -1;
	p->fn = st->fidx;
	p->kind = kind;
	p->birth = k;
	p->last_use = k;
	p->root = root;
	p->destroy_sym = NO_SYMBOL;
	p->birth_line = 1;
	p->birth_col = 1;
	if (st->start + k < st->ir->instr_count) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->line) p->birth_line = in->line;
		if (st->ir->origin_ids) {
			uint32_t node = st->ir->origin_ids[st->start + k];

			if (node && node < st->ir->ast->count) {
				if (!in->line) p->birth_line = st->ir->ast->nodes[node].line;
				p->birth_col = st->ir->ast->nodes[node].col;
			}
		}
	}
	return id;
}

static void touch_ident (FnState *st, int32_t id, uint32_t k)
{
	if (id < 0) return;
	Ident *p = st->d->idents + id;

	if (k > p->last_use) p->last_use = k;
	if (p->kind != IDENT_GLOBAL) return;
	if (p->last_fn != st->fidx && (!fn_runs_once(st->ir, p->last_fn)
			|| !fn_runs_once(st->ir, st->fidx))) p->multi = 1;
	p->last_fn = st->fidx;
}

static void touch_root (FnState *st, uint32_t root, uint32_t k)
{
	int32_t id = st->root_init[root];

	if (id >= 0) touch_ident(st, id, k);
	st->use_k[root] = k;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 0 && st->cells[i].root == root)
			st->cells[i].use_k = k;
}

static void escape_root (FnState *st, uint32_t root)
{
	if (st->root_init[root] >= 0) st->d->idents[st->root_init[root]].escaped = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root) st->d->idents[st->cells[i].ident].escaped = 1;
}

static void escape_ident (Destroyer *d, int32_t id, uint8_t why)
{
	Ident *p;

	if (id < 0) return;
	p = d->idents + id;
	if (!p->escape_why) p->escape_why = why;
	p->escaped = 1;
}

static void escape_repr (FnState *st, Repr *r, int32_t *roots)
{
	uint8_t why = r->cast_loss ? ESC_WHY_CAST : ESC_WHY_NONE;

	

	escape_ident(st->d, r->prov, why);
	escape_ident(st->d, r->derived, why);
	escape_ident(st->d, r->gref, why);
	if (r->alias >= 0 && roots[r->alias] >= 0)
		escape_ident(st->d, roots[r->alias], why);
}

static void escape_arg (FnState *st, Repr *r, int cells, uint32_t reg)
{
	escape_repr(st, r, st->root_init);
	if (!cells) return;
	if (r->alias >= 0) escape_root(st, (uint32_t)r->alias);
	int32_t oroot = r->origin >= 0 ? r->origin : (int32_t)reg;

	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 1
				&& ((int32_t)st->cells[i].root == oroot || (int32_t)st->cells[i].root == r->load_root))
			st->d->idents[st->cells[i].ident].escaped = 1;
}

static int32_t value_ident (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return -1;
	Repr *r = st->regs + reg;

	if (r->dead) return -1;
	return r->prov >= 0 ? r->prov : r->derived;
}

static int32_t global_ident (FnState *st, uint32_t g, uint32_t k)
{
	Destroyer *d = st->d;

	if (st->summary || g >= d->global_count) return -1;
	int32_t id = d->global_ids[g];

	if (id < 0) {
		id = new_ident(st, IDENT_GLOBAL, k, g);
		if (id < 0) return -1;
		IRGlobal *gl = st->ir->globals + g;
		Ident *p = d->idents + id;

		p->global = 1;
		p->pub = gl->is_pub;
		p->is_const = gl->is_const;
		p->foreign = gl->is_extern;
		p->last_fn = st->fidx;
		if (gl->owns_heap) p->owned = 1;
		p->release_sym = gl->release_sym;
		d->global_ids[g] = id;
	}
	touch_ident(st, id, k);
	return id;
}

static const char *local_name (Destroyer *d, uint32_t reg, uint16_t *len)
{
	SymbolTable *t = &d->sema->table;

	for (uint32_t i = 0; i < t->count; i++) {
		Symbol *s = t->symbols + i;

		if (s->kind == SYMBOL_VAR && s->depth && s->ir_id == reg && s->name) {
			*len = s->len;
			return s->name;
		}
	}
	return NULL;
}

static const char *ident_name (FnState *st, int32_t id, uint16_t *len)
{
	Ident *p = st->d->idents + id;

	if (p->global && p->root < st->ir->global_count) {
		IRGlobal *g = st->ir->globals + p->root;

		*len = g->len;
		return g->name;
	}
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id) {
			const char *name = local_name(st->d, r, len);

			if (name) return name;
		}
	return NULL;
}

static int is_cell_root (FnState *st, uint32_t root)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_SLICE) return 1;
	return type_kind(t) == TK_ARRAY && types[t].base == TYPE_u64;
}

static int cell_space (FnState *st, uint32_t root, int local)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_PTR) return local;
	if (type_kind(t) == TK_SLICE) return 1;
	if (type_kind(t) == TK_STRUCT) return 1;
	if (type_kind(t) != TK_ARRAY) return 0;
	if (types[t].base == TYPE_u64) return 1;
	TypeId elem = type_repr(types[t].base);

	return type_kind(elem) == TK_PTR || type_kind(elem) == TK_CLASS
			|| type_is_aggregate(elem);
}

static uint32_t class_sym_of (Destroyer *d, TypeId t)
{
	if (type_kind(t) == TK_PTR) t = types[t].base;
	if (type_kind(t) != TK_CLASS) return NO_SYMBOL;
	return class_destroy_sym(d, t);
}

static int32_t find_cell (FnState *st, uint32_t root, int64_t off, uint8_t space)
{
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && st->cells[i].root == root && st->cells[i].off == off
				&& st->cells[i].space == space)
			return (int32_t)i;
	return -1;
}

static void death_point (FnState *st, uint32_t u, uint32_t *point, uint8_t *before)
{
	*point = u;
	*before = 0;
	if (u < st->bstart || u >= st->bend) {
		*point = st->bend - 1;
		*before = 1;
	}
	while (*point + 1 < st->bend && st->ir->instrs[st->start + *point].op == IR_ARG)
		(*point)++;
	uint8_t op = st->ir->instrs[st->start + *point].op;

	if (op == IR_JMP || op == IR_JZ || op == IR_JNZ || op == IR_JMP_TBL
			|| op == IR_RET || op == IR_RETHI)
		*before = 1;
	else if (op == IR_LABEL)
		*before = 0;
	while (*before && *point > st->bstart
			&& st->ir->instrs[st->start + *point - 1].op == IR_ARG)
		(*point)--;
}

static void add_row (FnState *st, int32_t id, uint32_t reg, uint8_t cell, int64_t off, uint32_t point, uint8_t before, uint8_t space)
{
	Destroyer *d = st->d;

	if (d->insert_count >= d->insert_cap
			|| (d->idents[id].kind == IDENT_PARAM && !d->idents[id].owned)) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = point;
	ins->ident = (uint32_t)id;
	ins->reg = reg;
	ins->birth = d->idents[id].birth;
	ins->off = off;
	ins->before = before;
	ins->cell = cell;
	ins->global = 0;
	ins->space = space;
	ins->edge = 0;
	ins->defer = NO_DEFER;
}

static int defer_row_exists (FnState *st, uint32_t idx, int32_t id, uint32_t point, uint8_t before)
{
	Destroyer *d = st->d;

	for (uint32_t i = st->insert_mark; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;

		if (in->fn == st->fidx && in->defer == idx && (int32_t)in->ident == id
				&& in->point == point && in->before == before)
			return 1;
	}
	return 0;
}

static int has_live_alias (FnState *st, int32_t id)
{
	Destroyer *d = st->d;

	for (uint32_t j = st->ident_mark; j < d->ident_count; j++) {
		Ident *c = d->idents + j;

		if (c->fn == st->fidx && c->alias_of == id && !c->dropped && !c->exit_scheduled)
			return 1;
	}
	return 0;
}

static int add_defer_rows (FnState *st, int32_t id, uint32_t reg, uint8_t cell, int64_t off,
		uint32_t point, uint8_t before, uint8_t space, uint8_t edge)
{
	Destroyer *d = st->d;
	Ident *p = d->idents + id;
	int32_t aid = id;

	if (p->escaped || p->released) return 0;
	while (d->idents[aid].alias_of >= 0 && aid != d->idents[aid].alias_of)
		aid = d->idents[aid].alias_of;
	uint32_t bc = d->insert_count;
	int releases = 0;
	int escapes = 0;
	int added = 0;

	for (uint32_t s = 0; s < st->defer_n; s++) {
		uint32_t idx = st->defer_list[s];
		IRDefer *df = st->ir->defers + idx;

		if (!df->smart) continue;
		if (st->snap_ident[s] != id && st->snap_ident[s] != aid) continue;
		if (aid == id && st->snap_ident[s] == id && has_live_alias(st, id)) continue;
		if (aid != id) {
			if (st->snap_gen[s] != p->alias_gen) continue;
		} else if (df->var_reg < st->nn && st->snap_gen[s] != st->root_gen[df->var_reg])
			continue;
		if (cell && type_kind(type_repr(df->var_type)) == TK_CLASS) continue;
		if (defer_row_exists(st, idx, id, point, before)) continue;
		add_row(st, id, reg, cell, off, point, before, space);
		if (d->insert_count == bc) continue;
		d->inserts[d->insert_count - 1].defer = idx;
		d->inserts[d->insert_count - 1].edge = edge;
		df->fired = 1;
		if (df->body_releases) releases = 1;
		if (df->body_escapes) escapes = 1;
		added++;
		bc = d->insert_count;
	}
	if (releases) p->released = 1;
	return (releases || escapes) ? 2 : added;
}

static void add_insert (FnState *st, Death *dth)
{
	if (!st->record || dth->ident < 0) return;
	if (!dth->force && st->d->idents[dth->ident].in_container) return;
	if (!dth->owns) {
		st->d->idents[dth->ident].escaped = 1;
		return;
	}
	uint32_t point = dth->at;
	uint8_t before = dth->before;

	if (!before) {
		death_point(st, dth->use_k, &point, &before);
	} else {
		while (point > st->bstart
				&& st->ir->instrs[st->start + point - 1].op == IR_ARG) point--;
	}
	uint32_t bc = st->d->insert_count;
	int fired = add_defer_rows(st, dth->ident, dth->reg, dth->cell, dth->off, point, before, dth->space, 0);

	if (st->d->insert_count > bc) st->d->idents[dth->ident].unproven = 0;
	if (fired == 2 || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	if (has_live_alias(st, dth->ident)) return;
	add_row(st, dth->ident, dth->reg, dth->cell, dth->off, point, before, dth->space);
	if (st->d->insert_count > bc && !st->d->idents[dth->ident].escaped)
		st->d->idents[dth->ident].unproven = 0;
	if (dth->force && st->d->insert_count > bc)
		st->d->inserts[st->d->insert_count - 1].edge = 1;
}

static void kill_reg (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;
	Death dth = {
		.ident = r->dead ? -1 : (r->prov >= 0 ? r->prov : r->derived),
		.reg = reg, .off = 0, .use_k = k, .at = k,
		.cell = 0, .before = 1, .owns = r->prov >= 0
	};

	repr_clear(r);
	st->use_k[reg] = k;
	for (uint32_t i = st->ncell; i-- > 0;)
		if (st->cells[i].space == 1 && st->cells[i].root == reg) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	if (dth.ident >= 0 && !has_holder(st, dth.ident)) {
		if (dth.owns) st->d->idents[dth.ident].exit_scheduled = 1;
		add_insert(st, &dth);
	}
}

static void mark_dead (FnState *st, int32_t id);

static void kill_cell (FnState *st, uint32_t root, int64_t off, uint32_t k, uint8_t space)
{
	int32_t at = find_cell(st, root, off, space);

	if (at < 0) return;
	Death dth = {
		.ident = (int32_t)st->cells[at].ident, .reg = root,
		.off = st->cells[at].off, .use_k = k, .at = k,
		.cell = 1, .before = 1, .owns = 1, .space = space
	};

	st->ncell--;
	st->cells[at] = st->cells[st->ncell];
	int held = space == 0 ? has_other_holder(st, dth.ident, root)
			: has_holder(st, dth.ident);

	if (!held || types[st->fn->reg_types[root]].size > 8) {
		st->d->idents[dth.ident].exit_scheduled = 1;
		add_insert(st, &dth);
		mark_dead(st, dth.ident);
	}
}

static void put_cell (FnState *st, uint32_t root, int64_t off, uint32_t ident, uint32_t k, uint8_t space)
{
	int32_t at = find_cell(st, root, off, space);

	if (at < 0) {
		if (st->ncell >= CELL_CAP) {
			st->d->idents[ident].escaped = 1;
			st->d->idents[ident].unproven = 1;
			return;
		}
		at = (int32_t)st->ncell++;
	}
	st->cells[at].root = root;
	st->cells[at].off = off;
	st->cells[at].ident = ident;
	st->cells[at].use_k = k;
	st->cells[at].birth = k;
	st->cells[at].src_root = 0;
	st->cells[at].dead = 0;
	st->cells[at].space = space;
	st->cells[at].param = 0;
}

static int32_t param_slot_of (FnState *st, uint32_t reg)
{
	if (!st->param_regs) return -1;
	for (uint32_t i = 0; i < st->param_n; i++)
		if (st->param_regs[i] == reg) return (int32_t)i;
	return -1;
}

static void field_rec_add (FnState *st, uint8_t kind, uint32_t slot, int64_t off,
		TypeId type, const char *release, uint32_t destroy)
{
	if (!st->summary) return;
	for (uint32_t i = 0; i < st->frec_n; i++)
		if (st->frec_kind[i] == kind && st->frec_slot[i] == slot
				&& st->frec_off[i] == off)
			return;
	if (st->frec_n >= FIELD_REC_CAP) return;
	uint32_t i = st->frec_n++;

	st->frec_kind[i] = kind;
	st->frec_slot[i] = slot;
	st->frec_off[i] = off;
	st->frec_type[i] = type;
	st->frec_release[i] = release;
	st->frec_destroy[i] = destroy;
}

static TypeId field_type_at (FnState *st, uint32_t root, int64_t off)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_PTR) t = types[t].base;
	t = type_canon(t);
	if (type_kind(t) != TK_STRUCT && type_kind(t) != TK_CLASS)
		return TYPE_ERROR;
	for (uint16_t i = 0; i < types[t].field_count; i++)
		if ((int64_t)types[t].fields[i].offset == off)
			return types[t].fields[i].type;
	return TYPE_ERROR;
}

static void record_transfer (FnState *st, uint32_t root, int64_t off, int32_t id)
{
	int32_t slot = param_slot_of(st, root);
	TypeId ft;
	Ident *p;

	if (slot < 0 || id < 0) return;
	ft = field_type_at(st, root, off);
	if (ft == TYPE_ERROR) return;
	p = st->d->idents + id;
	if (!p->owned && !(p->kind == IDENT_STACK && p->inited
			&& p->destroy_sym != NO_SYMBOL))
		return;
	uint32_t dsym = p->destroy_sym;

	if (dsym == NO_SYMBOL && p->inited && type_kind(ft) == TK_PTR
			&& type_kind(types[ft].base) == TK_CLASS)
		dsym = class_destroy_sym(st->d, types[ft].base);
	field_rec_add(st, FREC_TRANSFER, (uint32_t)slot, off, ft,
			p->release_sym, dsym);
}

static void record_release (FnState *st, uint32_t reg, uint32_t k)
{
	int32_t root = -1;
	int64_t off = 0;
	uint32_t cur = reg;
	int32_t slot;
	TypeId ft;

	if (!st->summary || !(reg < st->nn)) return;
	for (int hop = 0; hop < 8 && cur < st->nn && root < 0; hop++) {
		Repr *r = st->regs + cur;
		IRInstr *d = NULL;

		if (r->load_root >= 0) {
			root = r->load_root;
			off += r->load_off;
			break;
		}
		if (r->alias >= 0) {
			root = r->alias;
			off += r->alias_off;
			break;
		}
		for (int32_t i = (int32_t)k - 1; i >= 0; i--) {
			IRInstr *cand = st->ir->instrs + st->start + i;

			if (cand->dst == cur) {
				d = cand;
				break;
			}
		}
		if (!d) break;
		if ((d->op == IR_ADD || d->op == IR_SUB) && d->src2 < st->nn
				&& st->regs[d->src2].is_const) {
			int64_t delta = st->regs[d->src2].const_val;

			off += d->op == IR_ADD ? delta : -delta;
			cur = d->src1;
		} else if (d->op == IR_MOVE || d->op == IR_EXTEND || d->op == IR_CVT) {
			cur = d->src1;
		} else if (param_slot_of(st, cur) >= 0) {
			root = (int32_t)cur;
		} else if (r->origin >= 0) {
			cur = (uint32_t)r->origin;
		} else break;
	}
	if (root < 0 || (uint32_t)root >= st->nn) return;
	slot = param_slot_of(st, (uint32_t)root);
	if (slot < 0) return;
	ft = field_type_at(st, (uint32_t)root, off);
	if (ft == TYPE_ERROR) ft = st->fn->reg_types[reg];
	field_rec_add(st, FREC_RELEASE, (uint32_t)slot, off, ft, NULL, NO_SYMBOL);
}

static int destroy_releases_field (FnState *st, TypeId root_type, int64_t off)
{
	TypeId cls = type_canon(root_type);
	uint32_t sym;

	if (type_kind(cls) == TK_PTR) cls = type_canon(types[cls].base);
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	sym = class_destroy_sym(st->d, cls);
	if (sym == NO_SYMBOL) return 0;
	for (uint32_t f = 0; f < st->ir->fn_count; f++) {
		IRFn *dfn = st->ir->fns + f;
		uint32_t decl = dfn->decl;

		if (decl == NO_NODE || decl >= st->ir->ast->count) continue;
		if (!(st->ir->ast->nodes[decl].flags & NODE_FLAG_DESTROY)) continue;
		if (st->ir->ast->nodes[decl].sym != sym) continue;
		for (uint32_t i = 0; i < dfn->field_rec_count; i++)
			if (dfn->field_rec_kind[i] == FREC_RELEASE
					&& dfn->field_rec_off[i] == off)
				return 1;
	}
	return 0;
}

static int32_t pointee_root (FnState *st, uint32_t reg, int64_t *off)
{
	if (!(reg < st->nn)) return -1;
	if (type_kind(st->fn->reg_types[reg]) != TK_PTR) return -1;
	Repr *r = st->regs + reg;

	if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn) {
		*off = r->load_off;
		return r->load_root;
	}
	return r->origin >= 0 ? r->origin : (int32_t)reg;
}

static int32_t cell_at_value (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return -1;
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);
	int32_t at = -1;

	if (root >= 0) at = find_cell(st, (uint32_t)root, off, 1);
	if (at < 0) at = find_cell(st, reg, 0, 0);
	return at >= 0 ? (int32_t)st->cells[at].ident : -1;
}

static void track_param_pointee (FnState *st, int32_t slot, int32_t id)
{
	if (slot < 0 || !st->param_pointee_ids) return;
	if (st->param_pointee_ids[slot] == -1) st->param_pointee_ids[slot] = id;
	else if (st->param_pointee_ids[slot] != id) st->param_pointee_ids[slot] = -2;
}

static int param_pointee_lazy (FnState *st, uint32_t root, int64_t off, uint32_t dst, uint32_t k)
{
	int32_t slot = param_slot_of(st, root);

	if (!st->summary || slot < 0 || st->param_pointee_ids[slot] != -1) return 0;
	int32_t id = new_ident(st, IDENT_PARAM, k, root);

	if (id < 0) return 0;
	st->param_pointee_ids[slot] = id;
	put_cell(st, root, off, (uint32_t)id, k, 1);
	if (dst < st->nn) {
		st->regs[dst].prov = id;
		st->regs[dst].load_root = (int32_t)root;
		st->regs[dst].load_off = off;
	}
	touch_ident(st, id, k);
	return 1;
}

static void exit_death (FnState *st, int32_t id, uint32_t reg, int cell, int64_t off, uint32_t use_k, uint8_t owns, uint8_t space, uint8_t force)
{
	Death dth = {
		.ident = id, .reg = reg, .off = off, .use_k = use_k, .at = 0,
		.cell = (uint8_t)cell, .before = 0, .owns = owns, .space = space,
		.force = force
	};

	add_insert(st, &dth);
}

static void make_heap_ident (FnState *st, uint32_t reg, uint32_t k)
{
	int32_t id = st->heap_at[k];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, reg);
		if (id < 0) return;
		st->heap_at[k] = id;
	}
	st->d->idents[id].owned = 1;
	if (reg < st->nn) st->regs[reg].prov = id;
}

static void root_stack_ident (FnState *st, uint32_t root, uint32_t sym, uint32_t k)
{
	int32_t id = st->root_ids[root];
	int32_t old = st->root_init[root];

	if (old >= 0 && !st->d->idents[old].dropped && !st->d->idents[old].escaped
			&& !has_live_alias(st, old)) {
		if (st->record) {
			Death dth = {
				.ident = old, .reg = root, .off = 0, .use_k = k, .at = k,
				.cell = 0, .before = 1, .owns = 1, .space = 0, .force = 0
			};

			st->d->idents[old].exit_scheduled = 1;
			add_insert(st, &dth);
		}
	}
	if (old >= 0) st->root_gen[root]++;
	if (sym == 0) sym = NO_SYMBOL;

	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		st->root_ids[root] = id;
	}
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->dropped = 0;
	p->exit_scheduled = 0;
	p->alias_of = -1;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
	st->root_init[root] = id;
	touch_ident(st, id, k);
}

static void purge_inserts (FnState *st, int32_t id);

static void make_elem_ident (FnState *st, uint32_t root, int64_t off, uint32_t sym, uint32_t k)
{
	TypeId leaf = st->fn->reg_types[root];

	while (type_kind(leaf) == TK_ARRAY) leaf = types[leaf].base;
	if (type_kind(leaf) != TK_CLASS || sym == NO_SYMBOL || sym == 0) return;
	if (!types[leaf].size || off % (int64_t)types[leaf].size != 0) return;
	uint32_t idx = root * st->elem_stride
			+ (uint32_t)(off / (int64_t)types[leaf].size);
	int32_t id = st->elem_ids[idx];

	if (id >= 0) purge_inserts(st, id);
	else {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		st->elem_ids[idx] = id;
	}
	put_cell(st, root, off, (uint32_t)id, k, 0);
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->dropped = 0;
	p->exit_scheduled = 0;
	p->alias_of = -1;
	p->destroy_sym = sym;
	touch_ident(st, id, k);
	int32_t at = find_cell(st, root, off, 0);

	if (at >= 0) st->cells[at].use_k = k;
}

static uint32_t field_slot (FnState *st, uint32_t root, int64_t off)
{
	uint32_t h = (root * 2654435761u) ^ (uint32_t)(off * 40503u);

	return h & (st->field_cap - 1);
}

static int32_t field_lookup (FnState *st, uint32_t root, int64_t off)
{
	uint32_t at = field_slot(st, root, off);

	for (uint32_t n = 0; n < st->field_cap; n++) {
		if (st->field_ids[at] < 0) return -1;
		if (st->field_roots[at] == root && st->field_offs[at] == off)
			return st->field_ids[at];
		at = (at + 1) & (st->field_cap - 1);
	}
	return -1;
}

static void field_insert (FnState *st, uint32_t root, int64_t off, int32_t id)
{
	uint32_t at = field_slot(st, root, off);

	for (uint32_t n = 0; n < st->field_cap && st->field_ids[at] >= 0; n++)
		at = (at + 1) & (st->field_cap - 1);
	if (st->field_ids[at] >= 0) return;
	st->field_ids[at] = id;
	st->field_roots[at] = root;
	st->field_offs[at] = off;
}

static void make_field_ident (FnState *st, uint32_t root, int64_t off, uint32_t sym, uint32_t k)
{
	int32_t at = find_cell(st, root, off, 0);
	int32_t id = at >= 0 ? (int32_t)st->cells[at].ident : field_lookup(st, root, off);

	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		field_insert(st, root, off, id);
	} else if (at < 0) {
		field_insert(st, root, off, id);
	}
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->destroy_sym = sym;
	p->dropped = 0;
	if (at < 0) put_cell(st, root, off, (uint32_t)id, k, 0);
}

static void make_stack_ident (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->alias < 0) return;
	uint32_t root = (uint32_t)r->alias;
	TypeId rt = st->fn->reg_types[root];

	if (type_kind(rt) == TK_CLASS) {
		if (r->alias_off == 0) root_stack_ident(st, root, sym, k);
		else if (param_slot_of(st, root) < 0 || st->summary)
			make_field_ident(st, root, r->alias_off, sym, k);
	} else if (type_kind(rt) == TK_ARRAY)
		make_elem_ident(st, root, r->alias_off, sym, k);
	else if (type_kind(rt) == TK_STRUCT)
		make_field_ident(st, root, r->alias_off, sym, k);
}

static void mark_dead (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id
				|| st->regs[r].gref == id) st->regs[r].dead = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((int32_t)st->cells[i].ident == id) st->cells[i].dead = 1;
}

static void mark_live (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id
				|| st->regs[r].gref == id) st->regs[r].dead = 0;
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((int32_t)st->cells[i].ident == id) st->cells[i].dead = 0;
}

/* A reinitializer (reset) lowers to destroy + init: the destroy must not emit
 * the free of a value that the following init keeps alive. */
static void purge_inserts (FnState *st, int32_t id)
{
	Destroyer *d = st->d;
	uint32_t j = 0;

	for (uint32_t i = 0; i < d->insert_count; i++)
		if ((int32_t)d->inserts[i].ident != id) d->inserts[j++] = d->inserts[i];
	d->insert_count = j;
}

static void warn_stack_array (FnState *st, Repr *r, IRFn *callee, uint32_t k)
{
	if (!st->record || !callee || r->alias < 0) return;
	if ((uint32_t)r->alias >= st->nn) return;
	TypeId t = st->fn->reg_types[r->alias];
	IRInstr *in = st->ir->instrs + st->start + k;

	if (type_kind(t) != TK_ARRAY || !in->line) return;
	error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, 1, 1 },
			"passing a stack array to '%.*s', which releases it",
			(int)callee->len, callee->name);
}

static void global_diag (FnState *st, int32_t id, uint32_t k)
{
	Ident *p = st->d->idents + id;
	IRInstr *in = st->ir->instrs + st->start + k;

	if (!st->record || (st->d->defer_mode == DESTROY_DEFER_ONLY && !st->d->diag_globals)
			|| p->warned || !in->line) return;
	if (!((p->foreign && p->owned)
			|| (p->pub && p->is_const && (p->owned || p->inited))))
		return;
	p->warned = 1;
	IRGlobal *g = st->ir->globals + p->root;

	error_report(st->d->sema->err, ERR_ERROR, (ErrorLoc){ in->line, 1, 1 },
			"cannot release global '%.*s': its lifetime is managed by the compiler",
			(int)g->len, g->name);
}

static void global_by (Ident *p, IRFn *callee)
{
	if (p->by || !callee) return;
	p->by = callee->name;
	p->by_len = callee->len;
}

static void release_elem_cells (FnState *st, Repr *r, uint32_t k)
{
	int32_t root = r->load_root >= 0 ? r->load_root : r->alias;
	uint32_t grown = 0;

	if (root < 0 || (uint32_t)root >= st->nn) return;
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;
		Ident *p = st->d->idents + c->ident;

		if (!c->dead && c->space == 2 && (int32_t)c->root == root
				&& p->inited && p->destroy_sym != NO_SYMBOL)
			grown++;
	}
	if (!grown) return;
	int64_t *offs = alloc_bytes(st->ir, sizeof(int64_t) * grown);
	uint32_t n = 0;

	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;
		Ident *p = st->d->idents + c->ident;

		if (!c->dead && c->space == 2 && (int32_t)c->root == root
				&& p->inited && p->destroy_sym != NO_SYMBOL)
			offs[n++] = c->off;
	}
	for (uint32_t i = 0; i < n; i++)
		kill_cell(st, (uint32_t)root, offs[i], k, 2);
}

static void warn_bad_release (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	Repr *r;
	const char *what = NULL;
	IRInstr *in;

	if (!st->record || !(reg < st->nn) || !callee) return;
	r = st->regs + reg;
	in = st->ir->instrs + st->start + k;
	if (!in->line) return;
	if (r->gref == -2) what = "a string literal";
	else if (r->gref >= 0) {
		Ident *gp = st->d->idents + r->gref;

		if (!((gp->foreign && gp->owned)
				|| (gp->pub && gp->is_const && (gp->owned || gp->inited))))
			what = "a global or static variable";
	}
	else if (r->alias >= 0) what = "a local variable";
	else if (r->prov >= 0 && st->d->idents[r->prov].kind == IDENT_STACK)
		what = "a stack value";
	else if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn
			&& st->root_init[r->load_root] >= 0
			&& st->d->idents[st->root_init[r->load_root]].kind == IDENT_STACK)
		what = "stack storage";
	else if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn
			&& type_kind(st->fn->reg_types[r->load_root]) == TK_SLICE) {
		for (int32_t i = (int32_t)k - 1; i >= 0 && !what; i--) {
			IRInstr *si = st->ir->instrs + st->start + i;

			if ((si->op == IR_STR_PTR || si->op == IR_STR_LOCAL)
					&& si->imm64 == 0 && si->src1 < st->nn
					&& si->src2 < st->nn
					&& st->regs[si->src1].alias == r->load_root
					&& st->regs[si->src2].alias >= 0
					&& (uint32_t)st->regs[si->src2].alias < st->nn
					&& type_kind(st->fn->reg_types[st->regs[si->src2].alias])
						== TK_ARRAY)
				what = "stack storage";
		}
	}
	if (!what) return;
	error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, 1, 1 },
			"passing a pointer to %s to '%.*s', which releases it;"
			" the memory does not come from the allocator",
			what, (int)callee->len, callee->name);
}

static void release_value (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	record_release(st, reg, k);
	warn_bad_release(st, reg, callee, k);
	Repr *r = st->regs + reg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	warn_stack_array(st, r, callee, k);
	if (id >= 0) {
		Ident *p = st->d->idents + id;

		release_elem_cells(st, r, k);
		p->released = 1;
		global_by(p, callee);
		mark_dead(st, id);
		return;
	}
	if (r->gref >= 0) {
		Ident *p = st->d->idents + r->gref;

		global_diag(st, r->gref, k);
		p->released = 1;
		global_by(p, callee);
		mark_dead(st, r->gref);
		return;
	}
	if (r->alias >= 0 && st->root_init[r->alias] >= 0)
		st->d->idents[st->root_init[r->alias]].released = 1;
}

static void param_consume (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	Repr *r = st->regs + reg;

	if (r->alias >= 0) {
		int32_t at = find_cell(st, (uint32_t)r->alias, r->alias_off, 0);

		if (at >= 0) {
			int32_t id = (int32_t)st->cells[at].ident;
			Ident *p = st->d->idents + id;

			p->released = 1;
			global_by(p, callee);
			mark_dead(st, id);
			return;
		}
		if ((uint32_t)r->alias < st->nn && st->regs[r->alias].prov >= 0) {
			int32_t id = st->regs[r->alias].prov;
			Ident *p = st->d->idents + id;

			p->released = 1;
			global_by(p, callee);
			mark_dead(st, id);
			return;
		}
	} else {
		int64_t off = 0;
		int32_t root = pointee_root(st, reg, &off);

		if (root >= 0) {
			int32_t at = find_cell(st, (uint32_t)root, off, 1);

			if (at >= 0) {
				int32_t id = (int32_t)st->cells[at].ident;
				Ident *p = st->d->idents + id;

				p->released = 1;
				global_by(p, callee);
				mark_dead(st, id);
				return;
			}
		}
	}
	release_value(st, reg, callee, k);
}

static void param_own (FnState *st, IRFn *fn, uint32_t reg, uint32_t slot, uint32_t k)
{
	Repr *r = st->regs + reg;

	uint32_t root;
	int64_t off;
	uint8_t space = 0;

	if (r->alias >= 0) {
		root = (uint32_t)r->alias;
		off = r->alias_off;
	} else {
		int32_t proot = pointee_root(st, reg, &off);

		if (proot < 0) return;
		root = (uint32_t)proot;
		space = 1;
	}
	uint32_t np = st->pcell_stride ? st->pcell_stride : 1;
	int32_t id = st->pcell_ids[k * np + slot];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		st->pcell_ids[k * np + slot] = id;
	}
	int32_t at = find_cell(st, root, off, space);

	if (at >= 0 && (int32_t)st->cells[at].ident != id) {
		int annotated = fn->param_annot && slot < fn->param_count
				&& (fn->param_annot[slot] & IR_PARAM_CELL);

		if (fn->count > 0 && !annotated)
			kill_cell(st, root, off, k, space);
		else
			st->d->idents[st->cells[at].ident].escaped = 1;
	}
	Ident *p = st->d->idents + id;

	p->owned = 1;
	p->pointee_owned = 0;
	p->release_sym = fn->param_cell_release[slot];
	p->cell_type = fn->param_cell_type[slot];
	put_cell(st, root, off, (uint32_t)id, k, space);
	if (!space && off == 0 && root < st->nn && !st->regs[root].dead) {
		st->regs[root].prov = id;
		st->regs[root].derived = -1;
	}
	touch_ident(st, id, k);
}

static void drop_value (FnState *st, uint32_t reg, uint32_t k, IRFn *callee)
{
	record_release(st, reg, k);
	Repr *r = st->regs + reg;
	int32_t id = value_ident(st, reg);

	if (id < 0) {
		if (r->gref >= 0) {
			Ident *g = st->d->idents + r->gref;

			global_diag(st, r->gref, k);
			g->dropped = 1;
			global_by(g, callee);
			mark_dead(st, r->gref);
			return;
		}
		if (r->alias >= 0 && st->root_init[r->alias] >= 0)
			st->d->idents[st->root_init[r->alias]].dropped = 1;
		return;
	}
	Ident *p = st->d->idents + id;

	release_elem_cells(st, r, k);
	p->dropped = 1;
	if (!p->by && callee) {
		p->by = callee->name;
		p->by_len = callee->len;
	}
	Death dth = {
		.ident = id, .reg = reg, .off = 0, .use_k = k, .at = k,
		.cell = 0, .before = 0, .owns = r->prov >= 0
	};

	mark_dead(st, id);
	if (!has_holder(st, id)) add_insert(st, &dth);
}

static void reinit_value (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	Repr *r = st->regs + reg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if ((sym == NO_SYMBOL || sym == 0) && reg < st->nn)
		sym = class_sym_of(st->d, st->fn->reg_types[reg]);

	if (id >= 0) {
		Ident *p = st->d->idents + id;

		p->inited = 1;
		p->dropped = 0;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
		mark_live(st, id);
		purge_inserts(st, id);
		return;
	}
	if (r->gref >= 0) {
		Ident *p = st->d->idents + r->gref;

		p->inited = 1;
		p->dropped = 0;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
		mark_live(st, r->gref);
		purge_inserts(st, r->gref);
		touch_ident(st, r->gref, k);
		return;
	}
	if (r->alias >= 0 && st->root_init[r->alias] >= 0) mark_live(st, st->root_init[r->alias]);
	make_stack_ident(st, reg, sym, k);
}

static void apply_effect (FnState *st, uint32_t reg, uint8_t eff, uint32_t sym, uint32_t k, IRFn *callee, int cells)
{
	if (!(reg < st->nn)) return;
	switch (eff)
	{
	case IR_EFFECT_RELEASED:
		release_value(st, reg, callee, k);
		break;
	case IR_EFFECT_DROPPED:
		drop_value(st, reg, k, callee);
		break;
	case IR_EFFECT_REINIT: reinit_value(st, reg, sym, k); break;
	case IR_EFFECT_NONE: break;
	default: escape_arg(st, st->regs + reg, cells, reg); break;
	}
}

static void warn_dead_use (FnState *st, int32_t id, uint32_t k, Ident *p)
{
	IRInstr *in = st->ir->instrs + st->start + k;
	uint16_t len = 0;
	const char *name = in->line ? ident_name(st, id, &len) : NULL;

	if (!name || !st->record || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	p->warned = 1;
	const char *by = p->by ? p->by : "?";
	uint16_t by_len = p->by ? p->by_len : 1;

	if (p->released)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, 1, 1 },
				"'%.*s' was released by '%.*s'; use after releasing",
				(int)len, name, (int)by_len, by);
	else if (p->may_released && !p->released && !p->dropped)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, 1, 1 },
				"'%.*s' may have been released on some paths"
				" ('%.*s'); possible use after releasing",
				(int)len, name, (int)by_len, by);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, 1, 1 },
				"'%.*s' was dropped by '%.*s'; use after dropping",
				(int)len, name, (int)by_len, by);
}

static void touch_reg (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	int32_t warn_id = r->prov >= 0 ? r->prov : r->gref;

	if (!st->in_args && r->dead && warn_id >= 0) {
		Ident *p = st->d->idents + warn_id;

		if (!p->warned && (p->released || p->dropped))
			warn_dead_use(st, warn_id, k, p);
	}
	if (!st->in_args && r->may_dead && warn_id >= 0) {
		Ident *p = st->d->idents + warn_id;

		if (!p->warned && p->may_released && !p->released && !p->dropped)
			warn_dead_use(st, warn_id, k, p);
	}
	if (r->prov >= 0) touch_ident(st, r->prov, k);
	if (r->derived >= 0) touch_ident(st, r->derived, k);
	if (r->gref >= 0) touch_ident(st, r->gref, k);
	if (r->alias >= 0) touch_root(st, (uint32_t)r->alias, k);
	if (warn_id >= 0 && !st->d->idents[warn_id].name) {
		uint16_t len = 0;
		const char *name = local_name(st->d, reg, &len);

		if (!name && r->load_root >= 0)
			name = local_name(st->d, (uint32_t)r->load_root, &len);
		if (name) {
			st->d->idents[warn_id].name = name;
			st->d->idents[warn_id].name_len = len;
		}
	}
	st->use_k[reg] = k;
}

static int cast_loses (FnState *st, uint32_t dst, uint32_t src)
{
	TypeId dt = type_repr(st->fn->reg_types[dst]);
	TypeId sct = type_repr(st->fn->reg_types[src]);

	if (dt == TYPE_ANY && sct != TYPE_ANY) return 1;
	if (type_kind(dt) == TK_PTR && types[dt].base == TYPE_VOID && sct != dt) return 1;
	return 0;
}

static int reg_live_out (FnState *st, uint32_t b, uint32_t r);

static void defer_move_fire (FnState *st, uint32_t dst, uint32_t src, uint32_t k)
{
	if (!st->record) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];
		int alias_alive = 0;

		if (!df->smart || df->cell_target || df->var_reg != dst) continue;
		if (type_kind(type_repr(df->var_type)) != TK_PTR) continue;
		if (st->snap_ident[s] < 0) continue;
		if (dst >= st->nn || st->regs[dst].prov != st->snap_ident[s]) continue;
		if (st->snap_gen[s] != st->root_gen[dst]) continue;
		if (value_ident(st, src) == st->snap_ident[s]) continue;
		for (uint32_t r = 0; r < st->nn; r++) {
			if (r == dst || st->regs[r].dead
					|| st->regs[r].prov != st->snap_ident[s])
				continue;
			if (reg_live_out(st, st->block_of[k], r)) alias_alive = 1;
			for (uint32_t u = k + 1; u < st->bend && !alias_alive; u++) {
				IRInstr *ui = st->ir->instrs + st->start + u;
				uint8_t org = st->ir->origins[st->start + u];

				if (org == IR_ORIGIN_DEFER_CLONE || org == IR_ORIGIN_DEFER_ANCHOR)
					continue;
				if (ui->dst == r) break;
				if (ui->src1 == r || ui->src2 == r
						|| (ui->op == IR_SELECT && ui->cond == r))
					alias_alive = 1;
			}
		}
		if (alias_alive) continue;
		add_defer_rows(st, st->snap_ident[s], dst, 0, 0, k, 1, 0, 0);
		st->root_gen[dst]++;
	}
}

static void copy_repr (FnState *st, uint32_t dst, uint32_t src, uint32_t k, uint8_t op)
{
	if (op == IR_MOVE) defer_move_fire(st, dst, src, k);
	kill_reg(st, dst, k);
	if (!(dst < st->nn) || !(src < st->nn)) return;
	Repr *d = st->regs + dst;

	*d = st->regs[src];
	if (op == IR_MOVE || op == IR_CVT || op == IR_EXTEND) {
		TypeId dt = type_repr(st->fn->reg_types[dst]);
		TypeId sct = type_repr(st->fn->reg_types[src]);
		int dt_loss = dt == TYPE_ANY
				|| (type_kind(dt) == TK_PTR && types[dt].base == TYPE_VOID);
		int sct_loss = sct == TYPE_ANY
				|| (type_kind(sct) == TK_PTR && types[sct].base == TYPE_VOID);

		if (cast_loses(st, dst, src)) d->cast_loss = 1;
		else if (!dt_loss && sct_loss) d->cast_loss = 0;
	}
	if (op != IR_MOVE) {
		d->is_const = 0;
		d->const_val = 0;
	}
	if (d->origin < 0) d->origin = (int32_t)src;
	st->use_k[dst] = k;
}

static void handle_const (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (!(in->dst < st->nn)) return;
	st->regs[in->dst].is_const = 1;
	st->regs[in->dst].const_val = in->imm64;
}

static void handle_addr_local (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	kill_reg(st, in->dst, k);
	if (!(in->dst < st->nn) || !(in->src1 < st->nn)) return;
	st->regs[in->dst].alias = (int32_t)in->src1;
	touch_root(st, in->src1, k);
}

static void handle_global_read (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t id = global_ident(st, in->target, k);

	kill_reg(st, in->dst, k);
	if (id < 0 || !(in->dst < st->nn)) return;
	st->regs[in->dst].gref = id;
	st->use_k[in->dst] = k;
}

static void take_global_owner (Destroyer *d, int32_t gid, Repr *r)
{
	Ident *g = d->idents + gid;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (id >= 0) {
		Ident *p = d->idents + id;

		g->owned |= p->owned;
		g->inited |= p->inited;
		if (p->owned) g->release_sym = p->release_sym;
		if (p->destroy_sym != NO_SYMBOL) g->destroy_sym = p->destroy_sym;
		p->escaped = 1;
		p->returned = 1;
		return;
	}
	if (r->gref >= 0) d->idents[r->gref].escaped = 1;
}

static void handle_store_global (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t gid = global_ident(st, in->target, k);

	touch_reg(st, in->src1, k);
	if (st->summary) {
		Repr *v0 = in->src1 < st->nn ? st->regs + in->src1 : NULL;
		int32_t vid0 = v0 && v0->prov >= 0 ? v0->prov : (v0 ? v0->derived : -1);

		if (vid0 >= 0)
			escape_ident(st->d, vid0, v0 && v0->cast_loss ? ESC_WHY_CAST : ESC_WHY_NONE);
		return;
	}
	if (gid < 0 || !st->record) return;
	IRGlobal *gl = st->ir->globals + in->target;
	Ident *p = st->d->idents + gid;
	int adopt = !p->stored && !gl->is_extern && !(gl->is_pub && !gl->is_const);
	Repr *v = in->src1 < st->nn ? st->regs + in->src1 : NULL;
	int32_t vid = v && v->prov >= 0 ? v->prov : (v ? v->derived : -1);
	int owned = (v && v->gref >= 0) || (vid >= 0
			&& (st->d->idents[vid].owned || st->d->idents[vid].inited));

	if (adopt) take_global_owner(st->d, gid, v);
	else if (owned) escape_repr(st, v, st->root_init);
	p->stored = 1;
	if (!adopt && (owned || p->owned || p->inited)) p->escaped = 1;
}

static void handle_add_sub (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	if (!(in->src1 < st->nn) || !(in->dst < st->nn)) {
		kill_reg(st, in->dst, k);
		return;
	}
	int32_t alias = st->regs[in->src1].alias;
	int32_t prov = st->regs[in->src1].prov >= 0
			? st->regs[in->src1].prov : st->regs[in->src1].derived;
	int64_t off = st->regs[in->src1].alias_off;
	int32_t origin = st->regs[in->src1].origin;

	if (origin < 0) origin = (int32_t)in->src1;
	kill_reg(st, in->dst, k);
	Repr *d = st->regs + in->dst;

	d->origin = origin;
	d->dyn_off = st->regs[in->src1].dyn_off;
	if (!(in->src2 < st->nn && st->regs[in->src2].is_const)) d->dyn_off = 1;

	if (alias != -1 && in->src2 < st->nn && st->regs[in->src2].is_const) {
		int64_t delta = st->regs[in->src2].const_val;

		d->alias = alias;
		d->alias_off = in->op == IR_ADD ? off + delta : off - delta;
		return;
	}
	if (in->src1 < st->nn && in->src2 < st->nn && st->regs[in->src1].is_const
			&& st->regs[in->src2].is_const) {
		d->is_const = 1;
		d->const_val = (int64_t)(in->op == IR_ADD
				? (uint64_t)st->regs[in->src1].const_val + (uint64_t)st->regs[in->src2].const_val
				: (uint64_t)st->regs[in->src1].const_val - (uint64_t)st->regs[in->src2].const_val);
	}
	if (prov >= 0) d->derived = prov;
	else if (alias >= 0 && type_kind(st->fn->reg_types[alias]) != TK_ARRAY)
		escape_root(st, (uint32_t)alias);
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
	if (st->regs[in->src1].load_root >= 0 && in->src2 < st->nn
			&& st->regs[in->src2].is_const) {
		int64_t delta = st->regs[in->src2].const_val;

		d->alias = (int32_t)in->src1;
		d->alias_off = st->regs[in->src1].load_off
				+ (in->op == IR_ADD ? delta : -delta);
		d->load_root = st->regs[in->src1].load_root;
	}
}

static void handle_load (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	kill_reg(st, in->dst, k);
	if (in->src1 < st->nn && in->dst < st->nn) {
		Repr *sr = st->regs + in->src1;

		if (sr->prov >= 0 && st->d->idents[sr->prov].pointee_owned)
			st->regs[in->dst].derived = sr->prov;
	}
	int64_t off = in->imm64;
	int32_t root = -1;
	uint8_t space = 0;

	if (in->op == IR_LD_LOCAL && in->src1 < st->nn) {
		root = (int32_t)in->src1;
	} else if (in->src1 < st->nn && st->regs[in->src1].alias != -1
			&& st->regs[in->src1].alias != ALIAS_SRET) {
		root = st->regs[in->src1].alias;
		off += st->regs[in->src1].alias_off;
		if (st->regs[root].load_root >= 0
				&& type_kind(st->fn->reg_types[st->regs[root].load_root]) == TK_SLICE) {
			root = st->regs[root].load_root;
			space = 2;
		}
	} else if (in->src1 < st->nn && is_cell_root(st, in->src1)) {
		root = (int32_t)in->src1;
	} else if (in->src1 < st->nn) {
		int64_t poff = 0;
		int32_t proot = pointee_root(st, in->src1, &poff);

		if (proot >= 0) {
			root = proot;
			off += poff;
			space = 1;
		}
	}
	if (root < 0) return;
	touch_root(st, (uint32_t)root, k);
	if (in->dst < st->nn && type_repr(st->fn->reg_types[root]) == TYPE_ANY)
		st->regs[in->dst].cast_loss = 1;
	int32_t at = find_cell(st, (uint32_t)root, off, space);

	if (at >= 0 && in->dst < st->nn) {
		TypeKind dk = type_kind(type_repr(st->fn->reg_types[in->dst]));

		st->cells[at].use_k = k;
		if (space != 0 || st->fn->reg_types[in->dst] == st->fn->reg_types[root]
				|| dk == TK_PTR || dk == TK_CLASS)
			st->regs[in->dst].prov = (int32_t)st->cells[at].ident;
		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
		touch_ident(st, (int32_t)st->cells[at].ident, k);
	} else if (at < 0 && space == 1 && in->dst < st->nn
			&& param_pointee_lazy(st, (uint32_t)root, off, in->dst, k)) {
		return;
	} else if (at < 0 && st->root_init[root] >= 0 && in->dst < st->nn
			&& type_kind(st->fn->reg_types[root]) == TK_CLASS) {
		TypeId t = st->fn->reg_types[in->dst];

		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
		if (type_kind(t) == TK_PTR || type_is_aggregate(t))
			st->d->idents[st->root_init[root]].escaped = 1;
	} else if (at < 0 && in->dst < st->nn && type_is_aggregate(st->fn->reg_types[root])) {
		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
	}
}

static int defer_snap_id (FnState *st, int32_t id);

static int class_copy_child (FnState *st, int32_t root, uint32_t src, uint32_t k, int32_t id)
{
	if (root < 0 || !(src < st->nn)) return 0;
	int32_t srcroot = st->regs[src].load_root;
	if (srcroot < 0 || srcroot == root) return 0;
	if (type_kind(st->fn->reg_types[root]) != TK_CLASS) return 0;
	if (type_kind(st->fn->reg_types[srcroot]) != TK_CLASS) return 0;
	if (st->fn->reg_types[root] != st->fn->reg_types[srcroot]) return 0;
	if (st->root_init[srcroot] < 0) return 0;
	if (id < 0) id = st->root_init[srcroot];
	int32_t cid = st->root_ids[root];
	if (cid >= 0 && st->d->idents[cid].alias_of < 0 && st->root_init[root] == cid
			&& (!st->record || has_live_alias(st, cid)))
		return 0;
	if (cid < 0) {
		cid = new_ident(st, IDENT_STACK, k, (uint32_t)root);
		if (cid < 0) return 0;
		st->root_ids[root] = cid;
	}
	Ident *cp = st->d->idents + cid;
	Ident *sp = st->d->idents + id;
	cp->alias_of = id;
	cp->alias_gen = st->root_gen[srcroot];
	cp->destroy_sym = sp->destroy_sym;
	cp->inited = 1;
	cp->dropped = 0;
	cp->escaped = 0;
	cp->released = 0;
	cp->exit_scheduled = 0;
	st->root_init[root] = cid;
	put_cell(st, (uint32_t)root, 0, (uint32_t)cid, k, 0);
	st->regs[root].prov = cid;
	touch_ident(st, cid, k);
	return 1;
}

static int repr_is_null (Repr *r, Repr *all, uint32_t nn)
{
	if (r->is_const) return r->const_val == 0;
	if (r->origin < 0 || (uint32_t)r->origin >= nn) return 0;
	return all[r->origin].is_const && all[r->origin].const_val == 0;
}

static int32_t dyn_base (FnState *st, int32_t root)
{
	int32_t base = root;

	while (base >= 0 && (uint32_t)base < st->nn) {
		if (st->regs[base].alias >= 0 && st->regs[base].alias != base)
			base = st->regs[base].alias;
		else if (st->regs[base].origin >= 0 && st->regs[base].origin != base)
			base = st->regs[base].origin;
		else
			break;
	}
	return base;
}

static int dyn_elem_ptr (FnState *st, int32_t base)
{
	TypeId t;
	TypeId elem;

	if (base < 0 || (uint32_t)base >= st->nn) return 0;
	t = st->fn->reg_types[base];
	if (type_kind(t) != TK_ARRAY) return 0;
	elem = type_repr(types[t].base);
	return type_kind(elem) == TK_PTR;
}

static int dyn_mark (FnState *st, int32_t root, int32_t id, uint32_t k)
{
	int32_t base = dyn_base(st, root);
	Ident *v;

	if (!dyn_elem_ptr(st, base)) return 0;
	v = st->d->idents + id;
	if (!v->owned) {
		st->dyn_state[base] = 2;
		return 0;
	}
	if (st->dyn_state[base] == 2) return 0;
	if (st->dyn_state[base] == 1) {
		Ident *c = st->d->idents + st->dyn_ids[base];

		if (v->release_sym && c->release_sym && strcmp(v->release_sym, c->release_sym)) {
			st->dyn_state[base] = 2;
			return 0;
		}
	} else {
		int32_t cid = new_ident(st, IDENT_STACK, k, (uint32_t)base);

		if (cid < 0) return 0;
		st->dyn_ids[base] = cid;
		st->dyn_state[base] = 1;
		st->d->idents[cid].container = 1;
		st->d->idents[cid].owned = 1;
		st->d->idents[cid].release_sym = v->release_sym;
		st->d->idents[cid].cell_type = types[st->fn->reg_types[base]].base;
	}
	v->returned = 1;
	v->in_container = 1;
	touch_ident(st, st->dyn_ids[base], k);
	return 1;
}

static void dyn_taint (FnState *st, int32_t root)
{
	int32_t base = dyn_base(st, root);

	if (dyn_elem_ptr(st, base)) st->dyn_state[base] = 2;
}

static void handle_store_ident (FnState *st, int32_t root, int64_t off, uint32_t k, int32_t id, int local, uint8_t space, uint32_t src)
{
	if (space == 2 && root >= 0) {
		kill_cell(st, (uint32_t)root, off, k, 2);
		put_cell(st, (uint32_t)root, off, (uint32_t)id, k, 2);
		touch_ident(st, id, k);
		return;
	}
	if (space == 1 && root >= 0 && dyn_mark(st, root, id, k)) return;
	if (space == 1 && root >= 0) {
		kill_cell(st, (uint32_t)root, off, k, 1);
		put_cell(st, (uint32_t)root, off, (uint32_t)id, k, 1);
		if (param_slot_of(st, (uint32_t)root) >= 0)
			st->d->idents[id].returned = 1;
		if (st->summary) track_param_pointee(st, param_slot_of(st, (uint32_t)root), id);
		touch_ident(st, id, k);
		return;
	}
	if (off == 0 && class_copy_child(st, root, src, k, id)) return;
	if (root >= 0 && off == 0 && cell_space(st, (uint32_t)root, local)) {
		kill_cell(st, (uint32_t)root, off, k, 0);
		put_cell(st, (uint32_t)root, off, (uint32_t)id, k, 0);
		if (type_kind(st->fn->reg_types[root]) == TK_PTR && (uint32_t)root < st->nn) {
			st->regs[root].prov = id;
			st->regs[root].derived = -1;
		}
		touch_ident(st, id, k);
		return;
	}
	if (st->summary && root == ALIAS_SRET) return;
	if (root >= 0 && off > 0 && cell_space(st, (uint32_t)root, local)) {
		kill_cell(st, (uint32_t)root, off, k, space);
		put_cell(st, (uint32_t)root, off, (uint32_t)id, k, space);
		touch_ident(st, id, k);
		return;
	}
	if (root >= 0 && field_type_at(st, (uint32_t)root, off) != TYPE_ERROR) {
		kill_cell(st, (uint32_t)root, off, k, 0);
		put_cell(st, (uint32_t)root, off, (uint32_t)id, k, 0);
		touch_ident(st, id, k);
		return;
	}
	if (root == ALIAS_SRET) {
		st->d->idents[id].returned = 1;
		st->d->idents[id].escaped = 1;
		touch_ident(st, id, k);
		return;
	}
	if (root >= 0 && dyn_mark(st, root, id, k)) return;
	st->d->idents[id].escaped = 1;
}

static int32_t load_source_root (FnState *st, uint32_t reg, uint32_t k, int64_t *off)
{
	for (int32_t i = (int32_t)k - 1; i >= 0; i--) {
		IRInstr *d = st->ir->instrs + st->start + i;

		if (d->dst != reg) continue;
		if (d->op != IR_LD_PTR && d->op != IR_LD_LOCAL) return -1;
		if (!(d->src1 < st->nn) || st->regs[d->src1].alias < 0) return -1;
		*off = st->regs[d->src1].alias_off + d->imm64;
		return st->regs[d->src1].alias;
	}
	return -1;
}

static void handle_store_copy (FnState *st, IRInstr *in, uint32_t k, int32_t root, int64_t off)
{
	int32_t srcroot;

	if (root < 0 || !(in->src2 < st->nn)) return;
	srcroot = st->regs[in->src2].load_root;
	if (srcroot < 0) {
		int64_t soff = -1;

		srcroot = load_source_root(st, in->src2, k, &soff);
		if (soff != 0) srcroot = -1;
	}
	if (srcroot >= 0 && srcroot != root && st->root_init[srcroot] >= 0) {
		TypeId ft = field_type_at(st, (uint32_t)root, off);
		int32_t tid = st->root_init[srcroot];

		if (ft != TYPE_ERROR && type_kind(ft) == TK_CLASS
				&& type_canon(ft) == type_canon(st->fn->reg_types[srcroot])) {
			int32_t at = find_cell(st, (uint32_t)root, off, 0);
			uint32_t sym = st->d->idents[tid].destroy_sym;

			make_field_ident(st, (uint32_t)root, off, sym, k);
			at = find_cell(st, (uint32_t)root, off, 0);
			if (at >= 0) {
				Ident *fid = st->d->idents + st->cells[at].ident;

				fid->alias_of = tid;
				fid->alias_gen = st->root_gen[srcroot];
			}
			return;
		}
	}
	if (class_copy_child(st, root, in->src2, k, -1)) return;
	srcroot = st->regs[in->src2].load_root;
	if (srcroot < 0 || srcroot == root) return;
	if (type_kind(st->fn->reg_types[root]) != TK_CLASS) return;
	if (type_kind(st->fn->reg_types[srcroot]) != TK_CLASS) return;
	if (st->fn->reg_types[root] != st->fn->reg_types[srcroot]) return;
	if (st->root_init[srcroot] >= 0) st->d->idents[st->root_init[srcroot]].escaped = 1;
}

static void ret_list_add (FnState *st, uint32_t i, int32_t id, int pointee)
{
	int64_t *list = pointee ? st->ret_plist : st->ret_list;
	uint32_t *pn = pointee ? &st->ret_plist_n : &st->ret_list_n;
	uint32_t *pc = pointee ? &st->ret_plist_cap : &st->ret_list_cap;
	int64_t code = ((int64_t)(i + 1) << 32) | (uint32_t)id;

	if (*pn >= *pc) {
		uint32_t cap = *pc ? *pc * 2 : 16;

		list = arena_realloc(st->ir->arena, list,
				sizeof(int64_t) * *pc, sizeof(int64_t) * cap);
		*pc = cap;
		if (pointee) st->ret_plist = list;
		else st->ret_list = list;
	}
	list[(*pn)++] = code;
}

static void ret_track (FnState *st, uint32_t i, int32_t id)
{
	if (i >= st->ret_n) return;
	if (st->ret_ids[i] == RET_UNSET) st->ret_ids[i] = id;
	else if (st->ret_ids[i] != id) st->ret_ids[i] = RET_CONFLICT;
	ret_list_add(st, i, id, 0);
	if (id < 0) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df;

		if (st->snap_ident[s] != id) continue;
		df = st->ir->defers + st->defer_list[s];
		if (df->smart) {
			df->returns_value = 1;
			df->ret_slot = i;
		}
	}
}

static void ret_track_pointee (FnState *st, uint32_t i, int32_t id)
{
	if (i >= st->ret_n || !st->ret_pointee_ids) return;
	if (st->ret_pointee_ids[i] == -1) st->ret_pointee_ids[i] = id;
	else if (st->ret_pointee_ids[i] != id) st->ret_pointee_ids[i] = -2;
	ret_list_add(st, i, id, 1);
}

static int32_t defer_snap_by_root (FnState *st, int32_t root);
static int32_t defer_snap_by_reg (FnState *st, uint32_t reg);

static void defer_slot_store (FnState *st, IRInstr *in, int32_t root, int64_t off, uint8_t space, uint32_t k)
{
	if (!st->record || root < 0) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];
		int32_t src_id = in->src2 < st->nn ? value_ident(st, in->src2) : -1;

		if (!df->smart || (int32_t)df->var_reg != root) continue;
		if (st->snap_ident[s] < 0) continue;
		if (df->cell_target) {
			int32_t at;

			if (df->var_off != off || df->var_space != space) continue;
			at = find_cell(st, (uint32_t)root, off, space);
			if (at < 0 || (int32_t)st->cells[at].ident != st->snap_ident[s])
				continue;
			if (src_id == st->snap_ident[s]) continue;
			add_defer_rows(st, st->snap_ident[s], (uint32_t)root, 1, off, k, 1, space, 0);
			st->root_gen[df->var_reg]++;
			continue;
		}
		if (space != 0 || off != 0) continue;
		if (df->var_reg >= st->nn || st->regs[df->var_reg].prov != st->snap_ident[s])
			continue;
		if (st->snap_gen[s] != st->root_gen[df->var_reg]) continue;
		TypeKind tk = type_kind(type_repr(df->var_type));

		if (tk == TK_CLASS) continue;
		if (!(types[df->var_type].size > 8 || type_is_struct_like(df->var_type)
				|| tk == TK_ARRAY || tk == TK_PTR))
			continue;
		if (type_dyn_rank(df->var_type) > 0 || tk == TK_SLICE
				|| (src_id >= 0 && src_id != st->snap_ident[s])
				|| (in->src2 < st->nn && (st->regs[in->src2].load_root >= 0
					|| st->regs[in->src2].alias >= 0
					|| st->regs[in->src2].from_call
					|| repr_is_null(st->regs + in->src2, st->regs, st->nn)))) {
			add_defer_rows(st, st->snap_ident[s], (uint32_t)root, 1, 0, k, 1, 0, 0);
			st->root_gen[df->var_reg]++;
		}
	}
}

static int store_cast_loss (FnState *st, IRInstr *in, int32_t root)
{
	TypeId at = type_repr(st->fn->reg_types[in->src1]);

	if (in->src2 < st->nn && st->regs[in->src2].cast_loss) return 1;
	if (at == TYPE_ANY) return 1;
	if (type_kind(at) == TK_PTR && types[at].base == TYPE_ANY) return 1;
	if (root >= 0 && type_repr(st->fn->reg_types[root]) == TYPE_ANY) return 1;
	return 0;
}

static TypeId slice_elem_type (FnState *st, int32_t root)
{
	TypeId t = type_repr(st->fn->reg_types[root]);

	if (type_kind(t) == TK_SLICE || type_kind(t) == TK_PTR
			|| type_kind(t) == TK_ARRAY)
		return type_repr(types[t].base);
	return t;
}

static int32_t slice_elem_root (FnState *st, IRInstr *in, int32_t root, uint8_t *space)
{
	uint32_t reg;

	if (root >= 0) return root;
	reg = in->src1;
	for (uint32_t hop = 0; hop < 8 && reg < st->nn; hop++) {
		Repr *a = st->regs + reg;

		if (a->load_root >= 0) {
			*space = 2;
			return a->load_root;
		}
		if (a->origin < 0 || (uint32_t)a->origin == reg) break;
		reg = (uint32_t)a->origin;
	}
	return -1;
}

static void slice_elem_dyn (FnState *st, IRInstr *in, int32_t root)
{
	int32_t croot = root;
	uint32_t reg = in->src1;
	int32_t cid = -1;

	for (uint32_t hop = 0; hop < 8 && reg < st->nn; hop++) {
		Repr *a = st->regs + reg;

		if (st->root_init[croot] >= 0) break;
		if (a->load_root >= 0) croot = a->load_root;
		else if (a->origin >= 0 && (uint32_t)a->origin != reg) reg = (uint32_t)a->origin;
		else break;
	}
	if (croot >= 0) {
		int32_t at = find_cell(st, (uint32_t)croot, 0, 1);

		cid = st->root_init[croot];
		if (cid < 0)
			cid = st->regs[croot].prov >= 0 ? st->regs[croot].prov
					: st->regs[croot].derived;
		if (cid < 0 && at < 0) at = find_cell(st, (uint32_t)croot, 0, 0);
		if (cid < 0 && at >= 0) cid = (int32_t)st->cells[at].ident;
	}
	if (cid >= 0 && !st->d->idents[cid].escape_why)
		st->d->idents[cid].escape_why = ESC_WHY_SLICE;
}

static int slice_elem_copy (FnState *st, IRInstr *in, int32_t root, int64_t off,
		uint8_t space, uint32_t k)
{
	int32_t sroot = st->regs[in->src2].load_root;
	int32_t tid = -1;
	Ident *tp;
	int64_t esz;
	int64_t eoff;
	int32_t at;
	int32_t id;
	Ident *p;

	root = slice_elem_root(st, in, root, &space);
	if (root < 0) return 0;
	if (type_kind(type_repr(st->fn->reg_types[root])) == TK_CLASS) return 0;
	TypeId leaf = slice_elem_type(st, root);

	if (type_kind(leaf) != TK_CLASS) return 0;
	if (sroot >= 0 && (uint32_t)sroot < st->nn) tid = st->root_init[sroot];
	if (tid < 0) return 0;
	tp = st->d->idents + tid;
	if (!tp->inited || tp->destroy_sym == NO_SYMBOL) return 0;
	if (st->regs[in->src1].dyn_off) {
		slice_elem_dyn(st, in, root);
		return 1;
	}
	esz = types[leaf].size;
	eoff = off - st->regs[in->src2].load_off;
	if (!esz || eoff < 0 || eoff % esz) return 0;
	at = find_cell(st, (uint32_t)root, eoff, space);
	if (at >= 0 && (int32_t)st->cells[at].src_root == sroot) {
		st->cells[at].use_k = k;
		touch_ident(st, (int32_t)st->cells[at].ident, k);
		return 1;
	}
	if (at >= 0) kill_cell(st, (uint32_t)root, eoff, k, space);
	id = new_ident(st, IDENT_STACK, k, (uint32_t)root);
	if (id < 0) return 1;
	p = st->d->idents + id;
	p->owned = 1;
	p->inited = 1;
	p->destroy_sym = tp->destroy_sym;
	put_cell(st, (uint32_t)root, eoff, (uint32_t)id, k, space);
	at = find_cell(st, (uint32_t)root, eoff, space);
	if (at >= 0) st->cells[at].src_root = (uint32_t)sroot;
	touch_ident(st, id, k);
	uint16_t nlen = 0;

	if (!local_name(st->d, (uint32_t)sroot, &nlen)) {
		tp->escaped = 1;
		tp->returned = 1;
	}
	return 1;
}

static void store_resolve_root (FnState *st, IRInstr *in, int32_t *root, int64_t *off, int *local, uint8_t *space)
{
	if (in->op == IR_STR_LOCAL && in->src1 < st->nn) {
		*root = (int32_t)in->src1;
		*local = 1;
	} else if (in->src1 < st->nn && st->regs[in->src1].alias != -1) {
		*root = st->regs[in->src1].alias;
		*off += st->regs[in->src1].alias_off;
		*local = 1;
		if (st->regs[in->src1].load_root >= 0) {
			*root = st->regs[in->src1].load_root;
			*space = 2;
		}
	} else if (in->src1 < st->nn && is_cell_root(st, in->src1)) {
		*root = (int32_t)in->src1;
	} else if (in->src1 < st->nn) {
		int64_t poff = 0;
		int32_t proot = pointee_root(st, in->src1, &poff);

		if (proot >= 0) {
			*root = proot;
			*off += poff;
			*space = 1;
		}
	}
	if (in->op == IR_STR_LOCAL && *root >= 0 && (uint32_t)*root < st->nn) {
		if (in->src2 < st->nn && st->regs[in->src2].is_const) {
			st->regs[*root].is_const = 1;
			st->regs[*root].const_val = st->regs[in->src2].const_val;
		} else {
			st->regs[*root].is_const = 0;
			st->regs[*root].const_val = 0;
		}
	}
}

static int store_class_copy (FnState *st, IRInstr *in, int32_t root, int64_t off, uint8_t space, uint32_t k)
{
	if (in->src2 < st->nn && st->regs[in->src2].class_ret >= 0 && root >= 0) {
		if (type_kind(st->fn->reg_types[root]) == TK_CLASS && off == 0) {
			root_stack_ident(st, (uint32_t)root,
					(uint32_t)st->regs[in->src2].class_ret, k);
			return 1;
		}
		if (type_kind(st->fn->reg_types[root]) == TK_CLASS && off > 0) {
			if (param_slot_of(st, (uint32_t)root) >= 0 && !st->summary)
				return 1;
			int32_t at = find_cell(st, (uint32_t)root, off, 0);

			if (at >= 0) kill_cell(st, (uint32_t)root, off, k, 0);
			make_field_ident(st, (uint32_t)root, off,
					(uint32_t)st->regs[in->src2].class_ret, k);
			return 1;
		}
		if (type_kind(st->fn->reg_types[root]) == TK_ARRAY) {
			make_elem_ident(st, (uint32_t)root, off,
					(uint32_t)st->regs[in->src2].class_ret, k);
			return 1;
		}
		if (type_kind(st->fn->reg_types[root]) == TK_STRUCT) {
			make_field_ident(st, (uint32_t)root, off,
					(uint32_t)st->regs[in->src2].class_ret, k);
			return 1;
		}
	}
	if (in->src2 < st->nn && st->regs[in->src2].load_root >= 0
			&& slice_elem_copy(st, in, root, off, space, k))
		return 1;
	return 0;
}

static void store_reassign_root (FnState *st, int32_t root, uint32_t k)
{
	Ident *op;
	int32_t old;

	if (root < 0) return;
	if (st->record) {
		uint32_t grown = 0;

		for (uint32_t i = 0; i < st->ncell; i++) {
			Cell *c = st->cells + i;
			Ident *p = st->d->idents + c->ident;

			if (!c->dead && c->space == 2 && (int32_t)c->root == root
					&& p->inited && p->destroy_sym != NO_SYMBOL)
				grown++;
		}
		if (grown) {
			int64_t *offs = alloc_bytes(st->ir, sizeof(int64_t) * grown);
			uint32_t n = 0;

			for (uint32_t i = 0; i < st->ncell; i++) {
				Cell *c = st->cells + i;
				Ident *p = st->d->idents + c->ident;

				if (!c->dead && c->space == 2 && (int32_t)c->root == root
						&& p->inited && p->destroy_sym != NO_SYMBOL)
					offs[n++] = c->off;
			}
			for (uint32_t i = 0; i < n; i++)
				kill_cell(st, (uint32_t)root, offs[i], k, 2);
		}
	}
	if (st->root_init[root] < 0) return;
	old = st->root_init[root];
	op = st->d->idents + old;
	if (st->record && !op->dropped && !op->escaped && !op->exit_scheduled
			&& !has_live_alias(st, old)) {
		Death dth = {
			.ident = old, .reg = (uint32_t)root, .off = 0, .use_k = k, .at = k,
			.cell = 0, .before = 1, .owns = 1, .space = 0, .force = 0
		};

		op->exit_scheduled = 1;
		add_insert(st, &dth);
	}
	st->root_gen[root]++;
}

static void store_sret (FnState *st, IRInstr *in, int32_t root, int64_t off)
{
	if (!(root == ALIAS_SRET && in->src2 < st->nn)) return;
	if (st->summary) {
		int32_t rid = value_ident(st, in->src2);
		int32_t did = defer_snap_by_reg(st, in->src2);

		if (did >= 0) rid = did;
		for (uint32_t i = 0; i < st->ret_n; i++) {
			int32_t pid;

			if ((int64_t)st->ret_offs[i] != off) continue;
			pid = cell_at_value(st, in->src2);
			if (rid >= 0) ret_track(st, i, rid);
			if (pid >= 0) ret_track_pointee(st, i, pid);
		}
	} else if (st->regs[in->src2].load_root >= 0
			&& st->root_init[st->regs[in->src2].load_root] >= 0) {
		int32_t did = defer_snap_by_root(st, st->regs[in->src2].load_root);

		st->d->idents[st->root_init[st->regs[in->src2].load_root]].escaped = 1;
		if (did >= 0) st->d->idents[did].escaped = 1;
	}
	{
		int32_t did = defer_snap_by_reg(st, in->src2);

		if (did >= 0) st->d->idents[did].escaped = 1;
	}
}

static int32_t store_value_id (FnState *st, IRInstr *in)
{
	int32_t id = value_ident(st, in->src2);

	if (id < 0 && in->src2 < st->nn && st->regs[in->src2].load_root >= 0) {
		int32_t at = find_cell(st, (uint32_t)st->regs[in->src2].load_root,
				st->regs[in->src2].load_off, 0);

		if (at >= 0) id = (int32_t)st->cells[at].ident;
	}
	return id;
}

static int store_through_loaded (FnState *st, IRInstr *in, int32_t root, int64_t off)
{
	if (root < 0 || !(in->src1 < st->nn) || (uint32_t)root >= st->nn) return 0;
	if (type_kind(st->fn->reg_types[root]) != TK_PTR) return 0;
	return st->regs[in->src1].load_root == root
			&& st->regs[in->src1].load_off == off;
}

static void store_kill_cell (FnState *st, IRInstr *in, int32_t root,
		int64_t off, int local, uint8_t space, uint32_t k)
{
	int through = store_through_loaded(st, in, root, off);

	if (!through && space >= 1 && root >= 0) {
		kill_cell(st, (uint32_t)root, off, k, space);
		if (st->summary && space == 1) {
			int32_t slot = param_slot_of(st, (uint32_t)root);

			if (slot >= 0 && st->param_pointee_ids[slot] >= 0)
				st->param_pointee_ids[slot] = -2;
		}
	} else if (!through && root >= 0 && cell_space(st, (uint32_t)root, local)) {
		kill_cell(st, (uint32_t)root, off, k, 0);
	}
	if (root >= 0 && !(in->src2 < st->nn
			&& repr_is_null(st->regs + in->src2, st->regs, st->nn)))
		dyn_taint(st, root);
}

static void store_transfer_mark (FnState *st, IRInstr *in, int32_t root,
		int64_t off, uint8_t space, int32_t id)
{
	int32_t slot;
	int32_t at;

	if (root < 0 || id < 0 || in->op == IR_STR_LOCAL) return;
	slot = param_slot_of(st, (uint32_t)root);
	if (slot < 0) return;
	st->d->idents[id].returned = 1;
	at = find_cell(st, (uint32_t)root, off, space);
	if (at >= 0) st->cells[at].param = 1;
	if (!st->summary) return;
	if (off == 0) track_param_pointee(st, slot, id);
	record_transfer(st, (uint32_t)root, off, id);
}

static int store_whole_root (FnState *st, IRInstr *in, int32_t root,
		int64_t off, uint8_t space, uint32_t k)
{
	int32_t srcroot;
	int64_t soff = -1;

	if (space != 0 || off != 0 || root < 0) return 0;
	if (in->op == IR_STR_LOCAL) return 1;
	if (type_kind(st->fn->reg_types[root]) == TK_SLICE) return 1;
	if (type_kind(st->fn->reg_types[root]) != TK_CLASS) return 0;
	if (!(in->src2 < st->nn)) return 0;
	srcroot = st->regs[in->src2].load_root;
	if (srcroot < 0) {
		srcroot = load_source_root(st, in->src2, k, &soff);
		if (soff != 0) return 0;
	}
	if (srcroot < 0 || (uint32_t)srcroot >= st->nn) return 0;
	return type_canon(st->fn->reg_types[srcroot])
			== type_canon(st->fn->reg_types[root]);
}

static void handle_store (FnState *st, IRInstr *in, uint32_t k)
{
	int64_t off = in->imm64;
	int32_t root = -1;
	int local = 0;
	uint8_t space = 0;

	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	store_resolve_root(st, in, &root, &off, &local, &space);
	if (root >= 0) touch_root(st, (uint32_t)root, k);
	defer_slot_store(st, in, root, off, space, k);
	if (store_class_copy(st, in, root, off, space, k)) {
		int32_t cid = -1;
		uint8_t cspace = space;
		int32_t at = root >= 0 ? find_cell(st, (uint32_t)root, off, space) : -1;

		if (at < 0 && root >= 0) {
			at = find_cell(st, (uint32_t)root, off, 0);
			cspace = 0;
		}
		if (at >= 0) cid = (int32_t)st->cells[at].ident;
		store_transfer_mark(st, in, root, off, cspace, cid);
		return;
	}
	if (store_whole_root(st, in, root, off, space, k))
		store_reassign_root(st, root, k);
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
	store_sret(st, in, root, off);
	int32_t id = store_value_id(st, in);

	if (id >= 0 && root < 0 && dyn_mark(st, in->src1, id, k)) return;
	if (id >= 0 && store_through_loaded(st, in, root, off)) {
		st->d->idents[id].escaped = 1;
		touch_ident(st, id, k);
		return;
	}
	if (id >= 0) {
		handle_store_ident(st, root, off, k, id, local, space, in->src2);
		if (st->d->idents[id].escaped && !st->d->idents[id].escape_why
				&& store_cast_loss(st, in, root))
			st->d->idents[id].escape_why = ESC_WHY_CAST;
		store_transfer_mark(st, in, root, off, space, id);
		return;
	}
	store_kill_cell(st, in, root, off, local, space, k);
	handle_store_copy(st, in, k, root, off);
	if (root >= 0) {
		int32_t at = find_cell(st, (uint32_t)root, off, 0);
		int32_t cid = at >= 0 ? (int32_t)st->cells[at].ident : -1;

		store_transfer_mark(st, in, root, off, 0, cid);
	}
}

static void handle_misc (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	if (in->op == IR_SELECT) touch_reg(st, in->cond, k);
	kill_reg(st, in->dst, k);
	if (in->op == IR_STR_LIT && in->dst < st->nn)
		st->regs[in->dst].gref = -2;
	if (in->op == IR_MUL && in->dst < st->nn && in->src1 < st->nn
			&& in->src2 < st->nn && (!st->regs[in->src1].is_const
			|| !st->regs[in->src2].is_const))
		st->regs[in->dst].dyn_off = 1;
	if (in->op == IR_MUL && in->dst < st->nn && in->src1 < st->nn
			&& in->src2 < st->nn && st->regs[in->src1].is_const
			&& st->regs[in->src2].is_const) {
		Repr *d = st->regs + in->dst;

		d->is_const = 1;
		d->const_val = (int64_t)((uint64_t)st->regs[in->src1].const_val
				* (uint64_t)st->regs[in->src2].const_val);
	}
	int benign = in->op == IR_EQ || in->op == IR_NE || in->op == IR_GT
			|| in->op == IR_GE || in->op == IR_LT || in->op == IR_LE
			|| in->op == IR_NOT_L;

	if (benign) return;
	if (in->src1 < st->nn) escape_repr(st, st->regs + in->src1, st->root_init);
	if (in->src2 < st->nn) escape_repr(st, st->regs + in->src2, st->root_init);
	if (in->op == IR_SELECT && in->cond < st->nn)
		escape_repr(st, st->regs + in->cond, st->root_init);
}

static void handle_rethi (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (in->dst < st->nn) st->regs[in->dst].from_call = 1;
	if (in->dst < st->nn && st->last_ret_class >= 0)
		st->regs[in->dst].class_ret = st->last_ret_class;
}

static void escape_return_load (FnState *st, uint32_t reg)
{
	if (!st->ret_class || !(reg < st->nn)) return;
	int32_t root = st->regs[reg].load_root;

	if (root >= 0 && st->root_init[root] >= 0)
		st->d->idents[st->root_init[root]].escaped = 1;
}

static void escape_value_cells (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return;
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);

	if (root < 0) return;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 1 && (int32_t)st->cells[i].root == root)
			st->d->idents[st->cells[i].ident].escaped = 1;
}

static void mark_returned (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->prov >= 0) st->d->idents[r->prov].returned = 1;
	if (r->derived >= 0) st->d->idents[r->derived].returned = 1;
	if (r->load_root >= 0 && st->root_init[r->load_root] >= 0)
		st->d->idents[st->root_init[r->load_root]].returned = 1;
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);

	if (root >= 0)
		for (uint32_t i = 0; i < st->ncell; i++)
			if (st->cells[i].space == 1 && (int32_t)st->cells[i].root == root)
				st->d->idents[st->cells[i].ident].returned = 1;
}

static int ret_transfers (FnState *st, uint32_t reg)
{
	TypeId t;

	if (!(reg < st->nn)) return 0;
	t = type_repr(st->fn->reg_types[reg]);
	return type_kind(t) == TK_PTR || type_kind(t) == TK_CLASS
			|| type_is_aggregate(t);
}

static void handle_ret (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t did = -1;

	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	if (in->src1 < st->nn) did = defer_snap_by_reg(st, in->src1);
	if (did < 0 && in->src2 < st->nn) did = defer_snap_by_reg(st, in->src2);
	if (st->summary) {
		int32_t id = in->src1 < st->nn && st->regs[in->src1].prov >= 0
				? st->regs[in->src1].prov : RET_NONE;

		if (did >= 0 && id == RET_NONE) id = did;
		if (in->src1 != NO_REG) {
			int32_t pid = cell_at_value(st, in->src1);

			ret_track(st, 0, id);
			if (pid >= 0) ret_track_pointee(st, 0, pid);
		}
		return;
	}
	if (did >= 0) {
		st->d->idents[did].escaped = 1;
		st->d->idents[did].returned = 1;
	}
	if (in->src1 < st->nn && ret_transfers(st, in->src1))
		escape_repr(st, st->regs + in->src1, st->root_init);
	if (in->src2 < st->nn && ret_transfers(st, in->src2))
		escape_repr(st, st->regs + in->src2, st->root_init);
	escape_return_load(st, in->src1);
	escape_return_load(st, in->src2);
	if (ret_transfers(st, in->src1)) escape_value_cells(st, in->src1);
	if (ret_transfers(st, in->src2)) escape_value_cells(st, in->src2);
	mark_returned(st, in->src1);
	mark_returned(st, in->src2);
	if (st->fn->sret != NO_REG && st->fn->sret < st->nn)
		for (uint32_t i = 0; i < st->ncell; i++)
			if ((int32_t)st->cells[i].root == (int32_t)st->fn->sret
					|| (int32_t)st->cells[i].root == ALIAS_SRET)
				st->d->idents[st->cells[i].ident].returned = 1;
}

static void handle_param (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (in->dst >= st->nn) return;
	st->regs[in->dst].origin = (int32_t)in->dst;
	if (in->dst == st->fn->sret) st->regs[in->dst].alias = ALIAS_SRET;
	if (in->target >= st->param_n || st->param_ids[in->target] < 0) return;
	st->regs[in->dst].prov = st->param_ids[in->target];
}

static void handle_arg (FnState *st, IRInstr *in, uint32_t k)
{
	st->in_args = 1;
	touch_reg(st, in->src1, k);
	st->in_args = 0;
	if (st->arg_n >= st->count) return;
	st->args[st->arg_n++] = (Pending){ in->target, in->src1 };
}

static uint32_t fn_ret_node (IR *ir, IRFn *fn)
{
	if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) return NO_NODE;
	ASTNode *n = ir->ast->nodes + fn->decl;

	if (n->child == NO_NODE) return NO_NODE;
	return ir->ast->nodes[n->child].next_bro;
}

static TypeId fn_ret_type_at (IR *ir, IRFn *fn, uint32_t i)
{
	uint32_t ret = fn_ret_node(ir, fn);

	if (ret == NO_NODE) return TYPE_VOID;
	ASTNode *n = ir->ast->nodes + ret;

	if (i == 0) return n->data_type;
	uint32_t c = n->child;

	for (uint32_t k = 1; c != NO_NODE && k < i; k++) c = ir->ast->nodes[c].next_bro;
	return c == NO_NODE ? TYPE_VOID : ir->ast->nodes[c].data_type;
}

static uint32_t fn_ret_count (IR *ir, IRFn *fn)
{
	uint32_t ret = fn_ret_node(ir, fn);

	if (ret == NO_NODE) return 0;
	uint32_t n = 1;

	for (uint32_t c = ir->ast->nodes[ret].child; c != NO_NODE; c = ir->ast->nodes[c].next_bro)
		n++;
	return n;
}

static const char *fn_ret_release (IRFn *fn, uint32_t i)
{
	if (fn->ret_count > 1) return fn->ret_releases ? fn->ret_releases[i] : NULL;
	return fn->ret_release;
}

static void ret_heap (FnState *st, uint32_t dst, uint32_t k, uint32_t sym,
		const char *release, int init)
{
	make_heap_ident(st, dst, k);
	if (!(dst < st->nn) || st->regs[dst].prov < 0) return;
	Ident *p = st->d->idents + st->regs[dst].prov;

	p->owned = 1;
	p->release_sym = release;
	if (!init) return;
	p->inited = 1;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
}

static void ret_cell (FnState *st, uint32_t root, uint32_t off, uint32_t k,
		uint32_t i, uint32_t sym, const char *release, int init, TypeId type)
{
	int32_t id = st->cell_ids[k * st->ret_stride + i];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		st->cell_ids[k * st->ret_stride + i] = id;
	}
	Ident *p = st->d->idents + id;

	p->owned = 1;
	p->release_sym = release;
	p->cell_type = type;
	if (init) {
		p->inited = 1;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
	}
	put_cell(st, root, off, (uint32_t)id, k, 0);
}

static void ret_pointee_cell (FnState *st, uint32_t root, uint32_t off, uint32_t k,
		uint32_t i, const char *release, TypeId type)
{
	int32_t id = st->cell_ids[k * st->ret_stride + i];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		st->cell_ids[k * st->ret_stride + i] = id;
	}
	Ident *p = st->d->idents + id;

	p->owned = 0;
	p->pointee_owned = 1;
	p->release_sym = release;
	p->cell_type = type;
	put_cell(st, root, off, (uint32_t)id, k, 0);
}

static void apply_one_ret (FnState *st, IRFn *fn, uint32_t ret, uint32_t i, IRInstr *in, uint32_t sret_reg, uint32_t k)
{
	uint8_t eff = fn->ret_count > 1 ? fn->ret_effects[i] : fn->ret_effect;
	uint32_t nslot = fn->ret_count > 1 ? fn->ret_count : 1;

	if (fn->ret_cell && i < nslot && fn->ret_cell[i]) {
		if (fn_ret_count(st->ir, fn) == 1 && !fn_uses_sret(st->ir, ret)) {
			if (in->dst < st->nn) {
				make_heap_ident(st, in->dst, k);
				if (st->regs[in->dst].prov >= 0) {
					Ident *p = st->d->idents + st->regs[in->dst].prov;

					p->owned = 0;
					p->pointee_owned = 1;
					p->release_sym = fn->ret_cell_release[i];
				}
			}
			return;
		}
		if (sret_reg < st->nn) {
			Repr *r = st->regs + sret_reg;

			if (r->alias >= 0 && r->alias_off == 0 && i < st->ret_stride)
				ret_pointee_cell(st, (uint32_t)r->alias, ret_off(st->ir, ret, i), k, i,
						fn->ret_cell_release[i], fn_ret_type_at(st->ir, fn, i));
		}
		return;
	}
	if (eff == IR_RET_NONE) {
		if (!fn->count && fn_ret_count(st->ir, fn) == 1
				&& !fn_uses_sret(st->ir, ret) && in->dst < st->nn
				&& type_kind(fn_ret_type_at(st->ir, fn, i)) == TK_PTR) {
			int32_t id = new_ident(st, IDENT_HEAP, k, in->dst);

			if (id >= 0) {
				st->d->idents[id].unproven = 1;
				st->regs[in->dst].prov = id;
			}
		}
		return;
	}
	TypeId t = fn_ret_type_at(st->ir, fn, i);
	uint32_t sym = class_sym_of(st->d, t);
	const char *release = (eff == IR_RET_RELEASE || eff == IR_RET_DELETE)
			? fn_ret_release(fn, i) : NULL;
	int init = eff == IR_RET_DELETE || eff == IR_RET_DROP;

	if (fn_ret_count(st->ir, fn) == 1 && !fn_uses_sret(st->ir, ret)) {
		if (in->dst >= st->nn) return;
		if (eff == IR_RET_DROP) {
			st->regs[in->dst].class_ret = (int32_t)sym;
			st->last_ret_class = (int32_t)sym;
		} else {
			ret_heap(st, in->dst, k, sym, release, init);
		}
		return;
	}
	if (sret_reg >= st->nn) return;
	Repr *r = st->regs + sret_reg;

	if (r->alias < 0 || r->alias_off != 0) return;
	uint32_t root = (uint32_t)r->alias;

	if (eff == IR_RET_DROP) {
		if (type_kind(st->fn->reg_types[root]) == TK_CLASS)
			root_stack_ident(st, root, sym, k);
		return;
	}
	if (i < st->ret_stride)
		ret_cell(st, root, ret_off(st->ir, ret, i), k, i, sym, release, init, t);
}

static void reg_add (FnState *st, uint32_t reg, uint32_t target, int *changed)
{
	uint32_t *set = st->reg_set + reg * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->reg_n[reg]; i++)
		if (set[i] == target) return;
	if (st->reg_n[reg] >= INDIRECT_CAP) {
		if (!st->reg_opaque[reg]) {
			st->reg_opaque[reg] = 1;
			*changed = 1;
		}
		return;
	}
	set[st->reg_n[reg]++] = target;
	*changed = 1;
}

static void slot_add (FnState *st, uint32_t slot, uint32_t target, int *changed)
{
	uint32_t *set = st->slot_set + slot * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->slot_n[slot]; i++)
		if (set[i] == target) return;
	if (st->slot_n[slot] >= INDIRECT_CAP) {
		if (!st->slot_opaque[slot]) {
			st->slot_opaque[slot] = 1;
			*changed = 1;
		}
		return;
	}
	set[st->slot_n[slot]++] = target;
	*changed = 1;
}

static void reg_add_all (FnState *st, uint32_t reg, uint32_t *set, uint32_t n, int *changed)
{
	for (uint32_t i = 0; i < n; i++)
		reg_add(st, reg, set[i], changed);
}

static void slot_add_reg (FnState *st, uint32_t slot, uint32_t reg, int *changed)
{
	uint32_t *set = st->reg_set + reg * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->reg_n[reg]; i++)
		slot_add(st, slot, set[i], changed);
	if ((st->reg_opaque[reg] || !st->reg_n[reg]) && !st->slot_opaque[slot]) {
		st->slot_opaque[slot] = 1;
		*changed = 1;
	}
}

static void reg_mark_opaque (FnState *st, uint32_t reg, int *changed)
{
	if (reg < st->nn && !st->reg_opaque[reg]) {
		st->reg_opaque[reg] = 1;
		*changed = 1;
	}
}

static void fnptrs_step (FnState *st, IRInstr *in, int *changed)
{
	switch (in->op)
	{
	case IR_FN_ADDR:
		if (in->dst < st->nn) reg_add(st, in->dst, in->target, changed);
		return;
	case IR_MOVE: case IR_EXTEND: case IR_CVT:
		if (in->dst < st->nn && in->src1 < st->nn) {
			reg_add_all(st, in->dst, st->reg_set + in->src1 * INDIRECT_CAP,
					st->reg_n[in->src1], changed);
			if (st->reg_opaque[in->src1]) reg_mark_opaque(st, in->dst, changed);
		}
		return;
	case IR_LD_LOCAL:
		if (in->dst < st->nn && in->src1 < st->nn) {
			reg_add_all(st, in->dst, st->slot_set + in->src1 * INDIRECT_CAP,
					st->slot_n[in->src1], changed);
			if (st->slot_opaque[in->src1]) reg_mark_opaque(st, in->dst, changed);
		}
		return;
	case IR_PARAM:
		reg_mark_opaque(st, in->dst, changed);
		return;
	case IR_ADDR_LOCAL:
		if (in->src1 < st->nn && !st->slot_opaque[in->src1]) {
			st->slot_opaque[in->src1] = 1;
			*changed = 1;
		}
		return;
	case IR_STR_LOCAL:
		if (in->src1 < st->nn && in->src2 < st->nn)
			slot_add_reg(st, in->src1, in->src2, changed);
		return;
	default: return;
	}
}

static void scan_fixpoint (FnState *st)
{
	for (uint32_t pass = 0; pass < 64; pass++) {
		int changed = 0;

		for (uint32_t k = 0; k < st->count; k++)
			fnptrs_step(st, st->ir->instrs + st->start + k, &changed);
		if (!changed) {
			st->call_ready = 1;
			return;
		}
	}
}

static int callee_supported (FnState *st, IRFn *cf)
{
	ASTNode *n;

	if (cf->ret_count > 1) return 0;
	if (type_is_aggregate(cf->ret_type)) return 0;
	if (cf->decl == NO_NODE || cf->decl >= st->ir->ast->count) return 1;
	n = st->ir->ast->nodes + cf->decl;
	if (n->flags & (NODE_FLAG_DESTROY | NODE_FLAG_INIT | NODE_FLAG_METHOD)) return 0;
	return 1;
}

static void scan_snapshot (FnState *st)
{
	st->call_off = alloc_bytes(st->ir, sizeof(uint32_t) * st->count);
	st->call_n = alloc_bytes(st->ir, sizeof(uint32_t) * st->count);
	st->call_pool = alloc_bytes(st->ir, sizeof(uint32_t) * st->count * INDIRECT_CAP);
	uint32_t used = 0;

	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;
		uint32_t *set;
		int ok = 1;

		st->call_off[k] = used;
		if (in->op != IR_CALL_IND || !(in->src1 < st->nn)) continue;
		if (st->reg_opaque[in->src1] || !st->reg_n[in->src1]) continue;
		set = st->reg_set + in->src1 * INDIRECT_CAP;
		for (uint32_t i = 0; i < st->reg_n[in->src1]; i++)
			if (!callee_supported(st, st->ir->fns + set[i])) ok = 0;
		if (!ok) continue;
		for (uint32_t i = 0; i < st->reg_n[in->src1]; i++)
			st->call_pool[used++] = set[i];
		st->call_n[k] = st->reg_n[in->src1];
	}
}

static void scan_fnptrs (FnState *st)
{
	st->reg_opaque = alloc_bytes(st->ir, st->nn);
	st->reg_n = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn);
	st->reg_set = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn * INDIRECT_CAP);
	st->slot_opaque = alloc_bytes(st->ir, st->nn);
	st->slot_n = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn);
	st->slot_set = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn * INDIRECT_CAP);
	scan_fixpoint(st);
	if (st->call_ready) scan_snapshot(st);
}

static int ind_join_set (FnState *st, uint32_t k, uint32_t **set, uint32_t *n)
{
	if (!st->call_pool || k >= st->count || !st->call_n[k]) return 0;
	*set = st->call_pool + st->call_off[k];
	*n = st->call_n[k];
	return 1;
}

static uint8_t join_eff (FnState *st, uint32_t *set, uint32_t n, uint32_t slot)
{
	uint8_t joined = 0;

	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];
		uint8_t eff;

		if (cf->param_cell && slot < cf->param_count && cf->param_cell[slot])
			eff = IR_EFFECT_ESCAPE;
		else if (cf->has_effects && cf->param_effects && slot < cf->effect_count)
			eff = cf->param_effects[slot];
		else if (cf->has_vararg_effect && slot >= cf->param_count)
			eff = cf->vararg_effect;
		else
			eff = IR_EFFECT_ESCAPE;
		if (!i) joined = eff;
		else if (eff != joined) return IR_EFFECT_ESCAPE;
	}
	return joined;
}

static int release_same (const char *a, const char *b)
{
	if (!a) a = "free";
	if (!b) b = "free";
	return strcmp(a, b) == 0;
}

static void join_ret (FnState *st, IRInstr *in, uint32_t *set, uint32_t n, uint32_t k)
{
	IRFn *cf0 = st->ir->fns + set[0];
	uint8_t eff = cf0->ret_effect;
	int uniform = 1;
	int any = 0;

	if (in->dst >= st->nn) return;
	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];

		if (cf->ret_effect != eff) uniform = 0;
		if (cf->ret_effect != IR_RET_NONE) any = 1;
	}
	if (uniform && eff == IR_RET_NONE) return;
	if (uniform && eff == IR_RET_RELEASE) {
		int same = 1;

		for (uint32_t i = 1; i < n; i++)
			if (!release_same(cf0->ret_release, st->ir->fns[set[i]].ret_release))
				same = 0;
		if (same) {
			ret_heap(st, in->dst, k, NO_SYMBOL, cf0->ret_release, 0);
			return;
		}
	}
	if (!any) return;
	ret_heap(st, in->dst, k, NO_SYMBOL, cf0->ret_release, 0);
	Repr *r = st->regs + in->dst;

	escape_ident(st->d, r->prov >= 0 ? r->prov : r->derived, ESC_WHY_INDIRECT);
}

static void ind_mark_arg (FnState *st, uint32_t val)
{
	Repr *r;

	if (!(val < st->nn)) return;
	r = st->regs + val;
	escape_ident(st->d, r->prov, ESC_WHY_INDIRECT);
	escape_ident(st->d, r->derived, ESC_WHY_INDIRECT);
}

static void apply_ret (FnState *st, IRFn *fn, IRInstr *in, uint32_t k, uint32_t sret_reg)
{
	uint32_t ret = fn_ret_node(st->ir, fn);
	uint32_t n = fn_ret_count(st->ir, fn);

	st->last_ret_class = -1;
	if (ret == NO_NODE) {
		if (in->dst < st->nn && fn->ret_effect != IR_RET_NONE)
			ret_heap(st, in->dst, k, NO_SYMBOL, fn->ret_release,
					fn->ret_effect == IR_RET_DELETE);
		return;
	}
	if (!n) return;
	if (n > 1 && !fn->ret_effects) return;
	for (uint32_t i = 0; i < n; i++)
		apply_one_ret(st, fn, ret, i, in, sret_reg, k);
}

typedef struct CallCtx {
	FnState *st;
	IRInstr *in;
	uint32_t k;
	IRFn *fn;
	int joined;
	uint32_t *jset;
	uint32_t jn;
	int32_t alias_val;
	uint32_t sret_reg;
	uint32_t first_arg;
	uint32_t n_args;
	int sret;
} CallCtx;

static void call_apply_args (CallCtx *cx)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;

	for (uint32_t i = 0; i < st->arg_n; i++) {
		Pending p = st->args[i];
		uint8_t eff = IR_EFFECT_ESCAPE;

		touch_reg(st, p.val, cx->k);
		if (i == 0) cx->first_arg = p.val;
		if (fn && fn->has_effects && fn->param_effects && p.slot < fn->effect_count)
			eff = fn->param_effects[p.slot];
		else if (fn && fn->has_vararg_effect && p.slot >= fn->param_count)
			eff = fn->vararg_effect;
		else if (cx->joined)
			eff = join_eff(st, cx->jset, cx->jn, p.slot);
		uint8_t cell = fn && fn->param_cell && p.slot < fn->param_count
				? fn->param_cell[p.slot] : 0;

		if (fn && fn->ret_alias_valid && p.slot == fn->ret_alias_arg) {
			cx->alias_val = (int32_t)p.val;
			continue;
		}
		apply_effect(st, p.val, eff, fn ? fn->destroy_sym : NO_SYMBOL, cx->k, fn, !cell);
		if (cx->joined && eff == IR_EFFECT_ESCAPE) ind_mark_arg(st, p.val);
		if (cell == 1) param_consume(st, p.val, fn, cx->k);
		else if (cell == 2) param_own(st, fn, p.val, p.slot, cx->k);
		if (cx->sret && p.slot == 0) cx->sret_reg = p.val;
	}
}

static void call_destroy_nop (CallCtx *cx)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;
	IRInstr *in = cx->in;

	if (!(fn && fn->decl != NO_NODE && fn->decl < st->ir->ast->count
			&& (st->ir->ast->nodes[fn->decl].flags & NODE_FLAG_DESTROY)
			&& cx->first_arg != NO_REG && cx->first_arg < st->nn))
		return;
	Repr *r = st->regs + cx->first_arg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (!(id >= 0 && st->d->idents[id].kind == IDENT_HEAP
			&& !st->d->idents[id].inited))
		return;
	in->op = IR_NOP;
	in->dst = NO_REG;
	in->src1 = NO_REG;
	in->src2 = NO_REG;
	for (uint32_t a = 1; a <= cx->n_args; a++)
		if (cx->k >= a && st->ir->instrs[st->start + cx->k - a].op == IR_ARG) {
			IRInstr *ai = st->ir->instrs + st->start + cx->k - a;

			ai->op = IR_NOP;
			ai->src1 = NO_REG;
		}
}

static void call_finish_ret (CallCtx *cx, int ind)
{
	FnState *st = cx->st;
	IRInstr *in = cx->in;
	IRFn *fn = cx->fn;
	uint32_t k = cx->k;

	kill_reg(st, in->dst, k);
	if (in->dst < st->nn) st->regs[in->dst].from_call = 1;
	if (cx->alias_val >= 0 && in->dst < st->nn && (uint32_t)cx->alias_val < st->nn) {
		st->regs[in->dst] = st->regs[cx->alias_val];
		st->regs[in->dst].from_call = 1;
		st->use_k[in->dst] = k;
		return;
	}
	if (cx->joined) {
		join_ret(st, in, cx->jset, cx->jn, k);
		return;
	}
	if (ind || !fn || (!fn->has_effects && fn->count)) return;
	apply_ret(st, fn, in, k, cx->sret_reg);
}

static void apply_field_transfers (FnState *st, IRFn *fn, uint32_t k)
{
	if (!fn->field_rec_count) return;
	for (uint32_t i = 0; i < fn->field_rec_count; i++) {
		uint32_t reg = NO_REG;
		int64_t off;
		uint32_t root;

		if (fn->field_rec_kind[i] != FREC_TRANSFER) continue;
		for (uint32_t a = 0; a < st->arg_n; a++)
			if (st->args[a].slot == fn->field_rec_slot[i]) reg = st->args[a].val;
		if (!(reg < st->nn) || st->regs[reg].alias < 0) continue;
		root = (uint32_t)st->regs[reg].alias;
		if (root >= st->nn) continue;
		off = st->regs[reg].alias_off + fn->field_rec_off[i];
		if (destroy_releases_field(st, st->fn->reg_types[root], off)) continue;
		if (find_cell(st, root, off, 0) >= 0) kill_cell(st, root, off, k, 0);
		if (type_kind(fn->field_rec_type[i]) == TK_CLASS) {
			make_field_ident(st, root, off, fn->field_rec_destroy[i], k);
		} else {
			int32_t id = new_ident(st, IDENT_HEAP, k, root);
			Ident *p;

			if (id < 0) continue;
			p = st->d->idents + id;
			p->owned = 1;
			p->inited = fn->field_rec_destroy[i] != NO_SYMBOL;
			p->release_sym = fn->field_rec_release[i];
			p->destroy_sym = fn->field_rec_destroy[i];
			p->cell_type = fn->field_rec_type[i];
			put_cell(st, root, off, (uint32_t)id, k, 0);
			touch_ident(st, id, k);
		}
	}
}

static void apply_call (FnState *st, IRInstr *in, uint32_t k)
{
	int ind = in->op == IR_CALL_IND;
	IRFn *fn = ind ? NULL : st->ir->fns + in->target;
	CallCtx cx;

	if (ind && in->src1 < st->nn && st->regs[in->src1].fn_of >= 0
			&& (uint32_t)st->regs[in->src1].fn_of < st->ir->fn_count) {
		fn = st->ir->fns + st->regs[in->src1].fn_of;
		ind = 0;
	}
	memset(&cx, 0, sizeof(cx));
	cx.st = st;
	cx.in = in;
	cx.k = k;
	cx.fn = fn;
	cx.alias_val = -1;
	cx.sret_reg = NO_REG;
	cx.first_arg = NO_REG;
	cx.n_args = st->arg_n;
	cx.joined = ind && ind_join_set(st, k, &cx.jset, &cx.jn);
	uint32_t rnode = fn ? fn_ret_node(st->ir, fn) : NO_NODE;

	cx.sret = rnode != NO_NODE && fn_uses_sret(st->ir, rnode);
	if (ind) touch_reg(st, in->src1, k);
	st->in_args = 1;
	call_apply_args(&cx);
	if (fn) apply_field_transfers(st, fn, k);
	if (ind && !cx.joined)
		for (uint32_t i = 0; i < st->arg_n; i++)
			ind_mark_arg(st, st->args[i].val);
	st->in_args = 0;
	st->arg_n = 0;
	call_destroy_nop(&cx);
	call_finish_ret(&cx, ind);
}


static int32_t defer_snapshot_ident (FnState *st, IRDefer *df, uint32_t k)
{
	Repr *xr;
	int32_t id;

	if (df->var_reg >= st->nn) return -1;
	xr = st->regs + df->var_reg;
	id = -1;
	if (df->cell_target) {
		int32_t at = find_cell(st, df->var_reg, df->var_off, df->var_space);

		if (at >= 0) return (int32_t)st->cells[at].ident;
	} else {
		id = xr->prov >= 0 ? xr->prov : xr->derived;
		if (id < 0 && st->root_init[df->var_reg] >= 0)
			id = st->root_init[df->var_reg];
		if (id < 0 && xr->alias >= 0 && (uint32_t)xr->alias < st->nn)
			id = st->root_init[xr->alias];
	}
	if (id >= 0) return id;
	if (xr->dead) return -1;
	id = st->defer_id_at[k];
	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, df->var_reg);
		if (id < 0) return -1;
		st->d->idents[id].defer_only = 1;
		st->defer_id_at[k] = id;
	}
	xr->prov = id;
	for (uint32_t r = 0; r < st->nn; r++) {
		int32_t o = st->regs[r].origin;
		uint32_t hops = 0;

		if (st->regs[r].dead || st->regs[r].prov >= 0) continue;
		while (o >= 0 && (uint32_t)o < st->nn && hops++ < 16) {
			if ((uint32_t)o == df->var_reg) {
				st->regs[r].prov = id;
				break;
			}
			if (st->regs[o].dead) break;
			o = st->regs[o].origin;
		}
	}
	return id;
}

static void defer_register_point (FnState *st, uint32_t slot, uint32_t k)
{
	IRDefer *df = st->ir->defers + st->defer_list[slot];

	st->snap_ident[slot] = df->smart ? defer_snapshot_ident(st, df, k) : -1;
	if (!st->summary) {
		df->snap_seen = 1;
		df->snap_id = (uint32_t)st->snap_ident[slot];
	}
	st->snap_gen[slot] = df->var_reg < st->nn ? st->root_gen[df->var_reg] : 0;
	memcpy(st->snap_regs[slot], st->regs, sizeof(Repr) * st->nn);
	memcpy(st->snap_use[slot], st->use_k, sizeof(uint32_t) * st->nn);
	memcpy(st->snap_roots[slot], st->root_init, sizeof(int32_t) * st->nn);
	memcpy(st->snap_cells[slot], st->cells, sizeof(Cell) * st->ncell);
	st->snap_ncell[slot] = st->ncell;
	st->snap_done[slot] = 1;
}

static int32_t defer_snap_by_root (FnState *st, int32_t root)
{
	if (root < 0) return -1;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (df->smart && (int32_t)df->var_reg == root && st->snap_ident[s] >= 0)
			return st->snap_ident[s];
	}
	return -1;
}

static int32_t defer_snap_by_reg (FnState *st, uint32_t reg)
{
	if (reg >= st->nn || st->regs[reg].dead) return -1;
	int32_t id = defer_snap_by_root(st, st->regs[reg].load_root);

	if (id >= 0) return id;
	int32_t o = st->regs[reg].origin;
	uint32_t hops = 0;

	while (o >= 0 && (uint32_t)o < st->nn && hops++ < 16) {
		if (st->regs[o].dead) break;
		id = defer_snap_by_root(st, st->regs[o].load_root);
		if (id >= 0) return id;
		id = defer_snap_by_root(st, o);
		if (id >= 0) return id;
		o = st->regs[o].origin;
	}
	return -1;
}

static uint32_t agg_root_reg (FnState *st, int32_t id, uint32_t reg)
{
	Ident *p = st->d->idents + id;

	if (p->root < st->nn && types[st->fn->reg_types[p->root]].size > 8) return p->root;
	return reg;
}

static void agg_prefer_cell (FnState *st, int32_t id, uint32_t *reg, uint8_t *cell, int64_t *off, uint8_t *cspace)
{
	if (*cell) return;
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (types[st->fn->reg_types[c->root]].size > 8) {
			*reg = c->root;
			*cell = 1;
			*off = c->off;
			*cspace = c->space;
			return;
		}
	}
}

static int defer_snap_id (FnState *st, int32_t id)
{
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (df->smart && st->snap_ident[s] == id) return 1;
	}
	return 0;
}

static int defer_home_reg (FnState *st, uint32_t reg)
{
	if (reg >= st->nn || st->regs[reg].prov < 0) return 0;
	for (uint32_t s = 0; s < st->defer_n; s++)
		if (st->snap_ident[s] == st->regs[reg].prov) return 1;
	return 0;
}

static int reg_redefined_after (FnState *st, uint32_t reg, uint32_t from)
{
	for (uint32_t k = from; k < st->count; k++)
		if (st->ir->instrs[st->start + k].dst == reg) return 1;
	return 0;
}

static int defer_ident_redefined (FnState *st, int32_t id, uint32_t from, uint32_t extra)
{
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || st->snap_ident[s] != id) continue;
		if (reg_redefined_after(st, df->var_reg, from)) return 1;
		if (extra != NO_REG && reg_redefined_after(st, extra, from)) return 1;
		for (uint32_t r = 0; r < st->nn; r++)
			if ((st->regs[r].prov == id || st->regs[r].derived == id)
					&& reg_redefined_after(st, r, from))
				return 1;
	}
	return 0;
}

static void analyze_instr (FnState *st, uint32_t k)
{
	IRInstr *in = st->ir->instrs + st->start + k;

	if (st->summary && st->ir->origins[st->start + k] == IR_ORIGIN_DEFER_CLONE) return;
	if (st->defer_at && st->defer_at[k] >= 0)
		defer_register_point(st, (uint32_t)st->defer_at[k], k);

	switch (in->op)
	{
	case IR_MOVE: case IR_EXTEND: case IR_CVT:
		touch_reg(st, in->src1, k);
		copy_repr(st, in->dst, in->src1, k, in->op);
		return;
	case IR_CONST: handle_const(st, in, k); return;
	case IR_FN_ADDR:
		kill_reg(st, in->dst, k);
		if (in->dst < st->nn) st->regs[in->dst].fn_of = (int32_t)in->target;
		return;
	case IR_ADDR_LOCAL: handle_addr_local(st, in, k); return;
	case IR_LD_GLOBAL: case IR_ADDR_GLOBAL: handle_global_read(st, in, k); return;
	case IR_STR_GLOBAL: handle_store_global(st, in, k); return;
	case IR_LD_PTR: case IR_LD_LOCAL: handle_load(st, in, k); return;
	case IR_STR_PTR: case IR_STR_LOCAL: handle_store(st, in, k); return;
	case IR_ADD: case IR_SUB: handle_add_sub(st, in, k); return;
	case IR_ARG: handle_arg(st, in, k); return;
	case IR_PARAM: handle_param(st, in, k); return;
	case IR_CALL: case IR_CALL_IND: apply_call(st, in, k); return;
	case IR_RET: handle_ret(st, in, k); return;
	case IR_RETHI: handle_rethi(st, in, k); return;
	default: handle_misc(st, in, k); return;
	}
}

static int reg_live_out (FnState *st, uint32_t b, uint32_t r)
{
	CfgBlock *blk = st->cfg.blocks + b;

	for (uint32_t s = 0; s < blk->succ_count; s++) {
		uint64_t *li = st->cfg.blocks[blk->succ[s]].live_in;

		if (li[r >> 6] & (1ull << (r & 63))) return 1;
	}
	return 0;
}

static int touches_root (FnState *st, uint32_t block, uint32_t root)
{
	CfgBlock *blk = st->cfg.blocks + block;
	uint32_t lo = blk->start - st->start;

	for (uint32_t k = lo; k < lo + blk->count; k++)
		if (st->ir->instrs[st->start + k].src1 == root) return 1;
	return 0;
}

static int reach_use (FnState *st, uint32_t b, uint32_t skip, uint32_t root)
{
	CfgBlock *blk = st->cfg.blocks + b;
	uint32_t sp = 0;

	memset(st->seen, 0, st->block_n);
	for (uint32_t i = 0; i < blk->succ_count; i++) {
		if (blk->succ[i] == skip || st->seen[blk->succ[i]]) continue;
		st->seen[blk->succ[i]] = 1;
		st->stk[sp++] = blk->succ[i];
	}
	while (sp) {
		uint32_t x = st->stk[--sp];
		CfgBlock *cur = st->cfg.blocks + x;

		if (touches_root(st, x, root)) return 1;
		for (uint32_t i = 0; i < cur->succ_count; i++) {
			if (cur->succ[i] == skip || st->seen[cur->succ[i]]) continue;
			st->seen[cur->succ[i]] = 1;
			st->stk[sp++] = cur->succ[i];
		}
	}
	return 0;
}

static int cell_param_rooted (FnState *st, int32_t id)
{
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id
				&& (st->cells[i].param
					|| (st->cells[i].space == 1
						&& param_slot_of(st, st->cells[i].root) >= 0)))
			return 1;
	return 0;
}

static int field_manually_released (FnState *st, int32_t id)
{
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id || c->space != 0) continue;
		if (c->root >= st->nn) continue;
		if (destroy_releases_field(st, st->fn->reg_types[c->root], c->off))
			return 1;
	}
	return 0;
}

static void exit_ident (FnState *st, uint32_t b, int32_t id, int force)
{
	if (st->d->idents[id].hoisted && st->d->idents[id].hoist_pred == b) return;
	if (cell_param_rooted(st, id)) {
		mark_dead(st, id);
		if (!st->summary) st->d->idents[id].escaped = 1;
		return;
	}
	if (has_live_alias(st, id)) return;
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || !(rp->prov == id || rp->derived == id)) continue;
		if (reg_live_out(st, b, r)) return;
	}
	if (!force)
		for (uint32_t i = 0; i < st->ncell; i++)
			if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id
					&& reg_live_out(st, b, st->cells[i].root)) return;
	uint32_t use = 0;
	uint32_t reg = NO_REG;
	uint32_t best = 0;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || !(rp->prov == id || rp->derived == id)) continue;
		if (st->use_k[r] > use) use = st->use_k[r];
		if (rp->prov == id && (reg == NO_REG || st->use_k[r] >= best)) {
			best = st->use_k[r];
			reg = r;
		}
	}
	int64_t off = 0;
	uint8_t cell = 0;
	uint8_t cspace = 0;

	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (c->use_k > use) use = c->use_k;
		if (reg == NO_REG && c->use_k >= best) {
			best = c->use_k;
			reg = c->root;
			off = c->off;
			cell = 1;
			cspace = c->space;
		}
	}
	agg_prefer_cell(st, id, &reg, &cell, &off, &cspace);
	if (!cell && reg != NO_REG) reg = agg_root_reg(st, id, reg);
	if (!cell && reg != NO_REG && defer_ident_redefined(st, id, st->bend, reg))
		return;
	mark_dead(st, id);
	if (reg != NO_REG) {
		st->d->idents[id].exit_scheduled = 1;
		exit_death(st, id, reg, cell, off, use, 1, cspace,
				st->d->idents[id].released
						&& st->pred_start[b + 1] - st->pred_start[b] <= 1);
	} else {
		st->d->idents[id].escaped = 1;
		st->d->idents[id].unproven = 1;
	}
}

static int ident_cell_alive (FnState *st, uint32_t b, int32_t id)
{
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id || !reg_live_out(st, b, c->root))
			continue;
		if (reach_use(st, b, st->block_of[c->birth], c->root)) return 1;
	}
	return 0;
}

static void exit_deaths (FnState *st, uint32_t b)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || rp->prov < 0 || reg_live_out(st, b, r)) continue;
		if (field_manually_released(st, rp->prov)) {
			mark_dead(st, rp->prov);
			st->d->idents[rp->prov].escaped = 1;
			st->d->idents[rp->prov].returned = 1;
			continue;
		}
		exit_ident(st, b, rp->prov, 0);
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || ident_cell_alive(st, b, (int32_t)c->ident)) continue;
		if (field_manually_released(st, (int32_t)c->ident)) {
			mark_dead(st, (int32_t)c->ident);
			st->d->idents[c->ident].escaped = 1;
			st->d->idents[c->ident].returned = 1;
			continue;
		}
		exit_ident(st, b, (int32_t)c->ident, 1);
	}
	for (uint32_t r = 0; r < st->nn; r++) {
		int32_t id = st->dyn_ids[r];
		Ident *p;

		if (id < 0 || st->dyn_state[r] != 1 || reg_live_out(st, b, r)) continue;
		p = st->d->idents + id;
		if (st->record && p->exit_scheduled) continue;
		if (st->record) p->exit_scheduled = 1;
		exit_death(st, id, r, 0, 0, st->bend > st->bstart ? st->bend - 1 : st->bstart,
				1, 0, 0);
	}
}

static int root_alias_live (FnState *st, uint32_t root)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].alias == (int32_t)root
				|| st->regs[r].load_root == (int32_t)root) return 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root) return 1;
	return 0;
}

static int ident_row_exists (FnState *st, int32_t id)
{
	for (uint32_t i = 0; i < st->d->insert_count; i++)
		if (st->d->inserts[i].fn == st->fidx && (int32_t)st->d->inserts[i].ident == id)
			return 1;
	return 0;
}

static void clear_dead_roots (FnState *st, uint32_t b)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (st->root_init[r] < 0 || root_alias_live(st, r)) continue;
		uint32_t init = st->block_of[st->d->idents[st->root_init[r]].birth];

		if (reg_live_out(st, b, r) && reach_use(st, b, init, r)) continue;
		if (defer_ident_redefined(st, st->root_init[r], st->bend, r))
			continue;
		for (uint32_t j = st->ident_mark; j < st->d->ident_count; j++)
			if (st->d->idents[j].fn == st->fidx
					&& st->d->idents[j].alias_of == st->root_init[r]
					&& st->d->idents[j].alias_gen == st->root_gen[r]) {
				st->root_init[r] = -1;
				break;
			}
		if (st->root_init[r] < 0) continue;
		if (!ident_row_exists(st, st->root_init[r]))
			exit_death(st, st->root_init[r], r, 0, 0, st->use_k[r], 1, 0, 0);
		st->root_init[r] = -1;
	}
}

static void block_exit (FnState *st, uint32_t b)
{
	exit_deaths(st, b);
	for (uint32_t r = 0; r < st->nn; r++)
		if (!reg_live_out(st, b, r) && !defer_home_reg(st, r))
			repr_clear(st->regs + r);
	for (uint32_t i = st->ncell; i-- > 0;)
		if (st->cells[i].dead || !reg_live_out(st, b, st->cells[i].root)) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	clear_dead_roots(st, b);
	st->arg_n = 0;
}

static int holder_live_in (FnState *st, uint32_t b, int32_t id)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (!rp->dead && (rp->prov == id || rp->derived == id)
				&& (li[r >> 6] & (1ull << (r & 63)))) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (!c->dead && (int32_t)c->ident == id
				&& (li[c->root >> 6] & (1ull << (c->root & 63)))) return 1;
	}
	return 0;
}

static int pred_row_exists (FnState *st, int32_t id, uint32_t lo, uint32_t hi)
{
	for (uint32_t i = 0; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && (int32_t)in->ident == id
				&& in->point >= lo && in->point < hi)
			return 1;
	}
	return 0;
}

static int edge_place_ok (FnState *st, uint32_t p, uint32_t b, uint8_t *before)
{
	CfgBlock *blk = st->cfg.blocks + p;
	IRInstr *last;

	*before = 1;
	if (!blk->count) return 0;
	last = st->ir->instrs + blk->start + blk->count - 1;
	if (last->op == IR_JMP)
		return cfg_label_block(st->ir, &st->cfg, last->target) == b;
	if (last->op == IR_JZ || last->op == IR_JNZ) {
		if (st->cfg.blocks[b].start != blk->start + blk->count) return 0;
		*before = 0;
		return 1;
	}
	if (last->op == IR_RET || last->op == IR_RETHI) return 0;
	return 1;
}

static int edge_inserts (FnState *st, uint32_t b, int32_t id)
{
	uint64_t *li = st->cfg.blocks[b].live_in;
	int added = 0;

	if (cell_param_rooted(st, id)) return 0;
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		uint32_t lo = blk->start - st->start;
		uint32_t hi = lo + blk->count;
		BlockState *ps = st->bs + p;
		int done = 0;

		if (!blk->reachable || blk->succ_count != 1 || blk->succ[0] != b
				|| pred_row_exists(st, id, lo, hi)) continue;
		for (uint32_t r = 0; r < st->nn && !done; r++) {
			Repr *er = ps->exit_regs + r;

			if (er->prov == id && !er->dead
					&& !(li[r >> 6] & (1ull << (r & 63)))) {
				uint32_t bc = st->d->insert_count;
				uint32_t areg = agg_root_reg(st, id, r);

				if (!defer_ident_redefined(st, id, hi, r)) {
					if (st->d->defer_mode != DESTROY_DEFER_ONLY)
						add_row(st, id, areg, 0, 0, hi - 1, 1, 0);
					if (st->d->insert_count > bc) {
						st->d->inserts[st->d->insert_count - 1].edge = 1;
						added++;
					}
					if (add_defer_rows(st, id, areg, 0, 0, hi - 1, 1, 0, 1)) added++;
				}
				done = 1;
			}
		}
		for (uint32_t i = 0; i < ps->exit_ncell && !done; i++) {
			Cell *c = ps->exit_cells + i;

			if (c->dead || (int32_t)c->ident != id
					|| param_slot_of(st, c->root) >= 0
					|| (li[c->root >> 6] & (1ull << (c->root & 63))))
				continue;
			uint32_t bc = st->d->insert_count;

			if (!defer_ident_redefined(st, id, hi, c->root)) {
				if (st->d->defer_mode != DESTROY_DEFER_ONLY)
					add_row(st, id, c->root, 1, c->off, hi - 1, 1, c->space);
				if (st->d->insert_count > bc) {
					st->d->inserts[st->d->insert_count - 1].edge = 1;
					added++;
				}
				if (add_defer_rows(st, id, c->root, 1, c->off, hi - 1, 1, c->space, 1))
					added++;
			}
		}
	}
	return added;
}

static int pred_block (FnState *st, uint32_t b, uint32_t p)
{
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++)
		if (st->preds[pi] == p) return 1;
	return 0;
}

static int defer_redefined_in_preds (FnState *st, uint32_t b, IRDefer *df)
{
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		CfgBlock *blk = st->cfg.blocks + st->preds[pi];

		for (uint32_t at = blk->start; at < blk->start + blk->count; at++)
			if (at > df->body_start - 1 && st->ir->instrs[at].dst == df->var_reg)
				return 1;
	}
	return 0;
}

static int dead_pred_reaches (FnState *st, uint32_t b, int32_t id)
{
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		Repr *er;
		int reaches = 0;

		if (!blk->reachable || !st->processed[p]) continue;
		for (uint32_t s = 0; s < blk->succ_count; s++)
			if (blk->succ[s] == b) reaches = 1;
		if (!reaches) continue;
		er = (st->bs + p)->exit_regs;
		for (uint32_t r = 0; r < st->nn; r++)
			if (er[r].dead && (er[r].prov == id || er[r].derived == id))
				return 1;
	}
	return 0;
}

static int pred_covered_rec (FnState *st, uint32_t p, int32_t id, uint32_t depth)
{
	CfgBlock *blk = st->cfg.blocks + p;
	Repr *er = (st->bs + p)->exit_regs;
	uint32_t lo = blk->start - st->start;
	uint32_t hi = lo + blk->count;
	int alive = 0;

	for (uint32_t r = 0; r < st->nn; r++)
		if (!er[r].dead && (er[r].prov == id || er[r].derived == id)) alive = 1;
	if (!alive || pred_row_exists(st, id, lo, hi)) return 1;
	if (!depth || !st->pred_start[p + 1] - st->pred_start[p]) return 0;
	for (uint32_t pi = st->pred_start[p]; pi < st->pred_start[p + 1]; pi++)
		if (!pred_covered_rec(st, st->preds[pi], id, depth - 1)) return 0;
	return 1;
}

static int entry_edge_fallback (FnState *st, uint32_t b, int32_t id)
{
	int added = edge_inserts(st, b, id);
	int multi = 0;

	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		CfgBlock *blk = st->cfg.blocks + st->preds[pi];

		if (blk->succ_count != 1 || blk->succ[0] != b) multi = 1;
	}
	if (!defer_snap_id(st, id)) {
		if (multi && !added && !dead_pred_reaches(st, b, id)) {
			int uncovered = 0;

			for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++)
				if (!pred_covered_rec(st, st->preds[pi], id, 2)) uncovered = 1;
			if (uncovered) return 0;
		}
		if (multi && !added) st->d->idents[id].unproven = 1;
		return 1;
	}
	if (!multi && added) return 1;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || st->snap_ident[s] != id) continue;
		if (defer_redefined_in_preds(st, b, df)) {
			st->d->idents[id].unproven = 1;
			return 1;
		}
	}
	uint32_t j = 0;

	for (uint32_t i = 0; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && (int32_t)in->ident == id && in->point < st->count
				&& pred_block(st, b, st->block_of[in->point]))
			continue;
		st->d->inserts[j++] = *in;
	}
	st->d->insert_count = j;
	return 0;
}

static void entry_ident_insert (FnState *st, uint32_t b, Death *dth)
{
	if (!st->record) return;
	if (dth->reg == NO_REG) {
		if (!edge_inserts(st, b, dth->ident)) {
			st->d->idents[dth->ident].escaped = 1;
			st->d->idents[dth->ident].unproven = 1;
		}
		return;
	}
	if (!dth->cell && st->regs[dth->reg].may_dead
			&& !st->d->idents[dth->ident].hoisted) {
		if (entry_edge_fallback(st, b, dth->ident)) return;
	}
	if (st->d->idents[dth->ident].exit_scheduled
			&& !st->d->idents[dth->ident].hoisted) {
		if (entry_edge_fallback(st, b, dth->ident)) return;
	}
	uint32_t bstart = st->cfg.blocks[b].start - st->start;
	uint8_t ebefore = st->ir->instrs[st->start + bstart].op == IR_LABEL ? 0 : 1;
	uint32_t bc = st->d->insert_count;
	int fired = add_defer_rows(st, dth->ident, dth->reg, dth->cell, dth->off, bstart, ebefore, dth->space, 0);

	if (st->d->insert_count > bc) st->d->idents[dth->ident].unproven = 0;
	if (fired == 2 || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	if (st->d->idents[dth->ident].in_container) return;
	add_row(st, dth->ident, dth->reg, dth->cell, dth->off, bstart, ebefore, dth->space);
	if (st->d->insert_count > bc && !st->d->idents[dth->ident].escaped)
		st->d->idents[dth->ident].unproven = 0;
}


static void entry_ident (FnState *st, uint32_t b, int32_t id)
{
	if (holder_live_in(st, b, id)) return;
	if (has_live_alias(st, id)) return;
	if (cell_param_rooted(st, id)) {
		mark_dead(st, id);
		if (!st->summary) {
			st->d->idents[id].escaped = 1;
			st->d->idents[id].returned = 1;
		}
		return;
	}
	if (field_manually_released(st, id)) {
		mark_dead(st, id);
		if (!st->summary) {
			st->d->idents[id].escaped = 1;
			st->d->idents[id].returned = 1;
		}
		return;
	}
	uint32_t reg = NO_REG;
	uint32_t best = 0;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if ((rp->dead && !rp->may_dead) || rp->prov != id) continue;
		if (reg == NO_REG || st->use_k[r] >= best) {
			best = st->use_k[r];
			reg = r;
		}
	}
	int64_t off = 0;
	uint8_t cell = 0;
	uint8_t cspace = 0;

	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (reg == NO_REG && c->use_k >= best) {
			best = c->use_k;
			reg = c->root;
			off = c->off;
			cell = 1;
			cspace = c->space;
		}
	}
	agg_prefer_cell(st, id, &reg, &cell, &off, &cspace);
	if (!cell && reg != NO_REG) reg = agg_root_reg(st, id, reg);
	mark_dead(st, id);
	Death dth = { .ident = id, .reg = reg, .off = off, .cell = cell, .space = cspace };

	entry_ident_insert(st, b, &dth);
}

static void entry_deaths (FnState *st, uint32_t b)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;
		uint32_t rel = st->cfg.blocks[b].start - st->start;

		if ((rp->dead && !rp->may_dead) || rp->prov < 0 || (li[r >> 6] & (1ull << (r & 63)))) continue;
		if (defer_ident_redefined(st, rp->prov, rel, r))
			continue;
		entry_ident(st, b, rp->prov);
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (li[c->root >> 6] & (1ull << (c->root & 63)))) continue;
		entry_ident(st, b, (int32_t)c->ident);
	}
}

static void merge_roots (FnState *st, uint32_t b, int32_t *other)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		if (st->root_init[r] == other[r]) continue;
		if (!(li[r >> 6] & (1ull << (r & 63)))) {
			st->root_init[r] = -1;
			continue;
		}
		if (st->root_init[r] < 0 || other[r] < 0) {
			int32_t keep = st->root_init[r] >= 0 ? st->root_init[r] : other[r];

			st->d->idents[keep].may_null = 1;
			st->root_init[r] = keep;
			continue;
		}
		if (st->root_init[r] >= 0) {
			st->d->idents[st->root_init[r]].escaped = 1;
			st->d->idents[st->root_init[r]].unproven = 1;
		}
		if (other[r] >= 0) {
			st->d->idents[other[r]].escaped = 1;
			st->d->idents[other[r]].unproven = 1;
		}
		st->root_init[r] = -1;
	}
}

static int cell_same (const Cell *a, const Cell *b)
{
	return a->root == b->root && a->off == b->off && a->ident == b->ident
		&& a->birth == b->birth && a->dead == b->dead && a->space == b->space;
}

static uint32_t cell_hash (const Cell *c)
{
	uint64_t h = 2166136261ull;

	h = (h ^ c->root) * 1099511628211ull;
	h = (h ^ (uint64_t)c->off) * 1099511628211ull;
	h = (h ^ (uint64_t)(uint32_t)c->ident) * 1099511628211ull;
	h = (h ^ c->birth) * 1099511628211ull;
	h = (h ^ c->dead) * 1099511628211ull;
	h = (h ^ c->space) * 1099511628211ull;
	h ^= h >> 29;
	return (uint32_t)h;
}

static uint32_t cell_index_cap (uint32_t n)
{
	uint32_t cap = 16;

	while (cap < n * 2) cap <<= 1;
	return cap;
}

static uint32_t *cell_index (FnState *st, const Cell *arr, uint32_t n)
{
	uint32_t cap = cell_index_cap(n);
	uint32_t *tab = alloc_bytes(st->ir, sizeof(uint32_t) * cap);

	memset(tab, 0, sizeof(uint32_t) * cap);
	for (uint32_t i = 0; i < n; i++) {
		uint32_t at = cell_hash(arr + i) & (cap - 1);

		while (tab[at]) at = (at + 1) & (cap - 1);
		tab[at] = i + 1;
	}
	return tab;
}

static int cell_index_has (const Cell *arr, const uint32_t *tab, uint32_t cap,
		const Cell *c)
{
	uint32_t at = cell_hash(c) & (cap - 1);

	while (tab[at]) {
		if (cell_same(arr + tab[at] - 1, c)) return 1;
		at = (at + 1) & (cap - 1);
	}
	return 0;
}

static void cell_escape_mark (FnState *st, const Cell *c)
{
	st->d->idents[c->ident].escaped = 1;
	st->d->idents[c->ident].unproven = 1;
}

static void merge_cells (FnState *st, uint32_t b, Cell *other, uint32_t other_n)
{
	uint64_t *li = st->cfg.blocks[b].live_in;
	uint32_t cap = cell_index_cap(other_n);
	uint32_t *tab = cell_index(st, other, other_n);

	for (uint32_t i = st->ncell; i-- > 0;) {
		Cell *c = st->cells + i;
		int live = (li[c->root >> 6] & (1ull << (c->root & 63))) != 0;
		int found = other_n && cell_index_has(other, tab, cap, c);

		if (!c->dead && live && !found) cell_escape_mark(st, c);
		if (c->dead || !live || !found) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	}
	cap = cell_index_cap(st->ncell);
	tab = cell_index(st, st->cells, st->ncell);
	for (uint32_t i = 0; i < other_n; i++) {
		Cell *c = other + i;
		int live = (li[c->root >> 6] & (1ull << (c->root & 63))) != 0;

		if (!c->dead && live && !(st->ncell && cell_index_has(st->cells, tab, cap, c)))
			cell_escape_mark(st, c);
	}
}

static void merge_pred (FnState *st, uint32_t b, uint32_t p)
{
	BlockState *ps = st->bs + p;
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *a = st->regs + r;
		Repr *x = ps->out + r;

		if (repr_eq(a, x)) continue;
		if (!(li[r >> 6] & (1ull << (r & 63)))) {
			int32_t pid = a->prov >= 0 ? a->prov : a->derived;
			int32_t xid = x->prov >= 0 ? x->prov : x->derived;

					if (pid >= 0 && pid == xid && a->dead != x->dead) {
				a->may_dead = 1;
				st->d->idents[pid].may_released = 1;
				st->d->idents[pid].released = 0;
			}
			continue;
		}
		{
			int32_t pid = a->prov >= 0 ? a->prov : a->derived;
			int32_t xid = x->prov >= 0 ? x->prov : x->derived;
			int32_t keep = -1;

			if (pid >= 0 && xid < 0 && repr_is_null(x, ps->out, st->nn)) {
				st->d->idents[pid].may_null = 1;
				a->prov = pid;
				a->derived = -1;
				a->dead = 0;
				continue;
			}
			if (xid >= 0 && pid < 0 && repr_is_null(a, st->regs, st->nn)) {
				st->d->idents[xid].may_null = 1;
				repr_clear(a);
				a->prov = xid;
				continue;
			}
			if (pid >= 0 && defer_snap_id(st, pid) && !st->d->idents[pid].escaped)
				keep = pid;
			else if (xid >= 0 && defer_snap_id(st, xid) && !st->d->idents[xid].escaped)
				keep = xid;
			escape_repr(st, a, st->root_init);
			escape_repr(st, x, ps->out_root);
			repr_clear(a);
			st->use_k[r] = 0;
			if (pid >= 0 && pid != keep) {
				st->d->idents[pid].unproven = 1;
				if (!st->d->idents[pid].escape_why)
					st->d->idents[pid].escape_why = ESC_WHY_JOIN;
			}
			if (xid >= 0 && xid != keep) {
				st->d->idents[xid].unproven = 1;
				if (!st->d->idents[xid].escape_why)
					st->d->idents[xid].escape_why = ESC_WHY_JOIN;
			}
			if (keep >= 0) {
				st->d->idents[keep].escaped = 0;
				a->prov = keep;
			}
		}
	}
	merge_roots(st, b, ps->out_root);
	merge_cells(st, b, ps->out_cells, ps->out_ncell);
}

static void load_pred (FnState *st, uint32_t p)
{
	BlockState *ps = st->bs + p;

	memcpy(st->regs, ps->out, sizeof(Repr) * st->nn);
	memcpy(st->use_k, ps->out_use, sizeof(uint32_t) * st->nn);
	memcpy(st->root_init, ps->out_root, sizeof(int32_t) * st->nn);
	memcpy(st->cells, ps->out_cells, sizeof(Cell) * ps->out_ncell);
	st->ncell = ps->out_ncell;
}

static void filter_live_in (FnState *st, uint32_t b)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++)
		if (!(li[r >> 6] & (1ull << (r & 63))) && !defer_home_reg(st, r))
			repr_clear(st->regs + r);
}

static int state_diff (FnState *st, Repr *regs, uint32_t *use, int32_t *roots, Cell *cells, uint32_t ncell)
{
	int diff = ncell != st->ncell;

	diff |= memcmp(use, st->use_k, sizeof(uint32_t) * st->nn) != 0;
	diff |= memcmp(roots, st->root_init, sizeof(int32_t) * st->nn) != 0;
	for (uint32_t r = 0; r < st->nn && !diff; r++)
		diff = !repr_eq(regs + r, st->regs + r);
	for (uint32_t i = 0; i < ncell && i < st->ncell && !diff; i++)
		diff = cells[i].root != st->cells[i].root || cells[i].off != st->cells[i].off
				|| cells[i].ident != st->cells[i].ident
				|| cells[i].use_k != st->cells[i].use_k
				|| cells[i].birth != st->cells[i].birth
				|| cells[i].dead != st->cells[i].dead || cells[i].space != st->cells[i].space;
	return diff;
}

static void state_store (FnState *st, Repr *regs, uint32_t *use, int32_t *roots, Cell *cells, uint32_t *ncell)
{
	memcpy(regs, st->regs, sizeof(Repr) * st->nn);
	memcpy(use, st->use_k, sizeof(uint32_t) * st->nn);
	memcpy(roots, st->root_init, sizeof(int32_t) * st->nn);
	memcpy(cells, st->cells, sizeof(Cell) * st->ncell);
	*ncell = st->ncell;
}

static int save_in (FnState *st, uint32_t b)
{
	BlockState *bs = st->bs + b;

	if (!state_diff(st, bs->in, bs->in_use, bs->in_root, bs->in_cells, bs->in_ncell))
		return 0;
	state_store(st, bs->in, bs->in_use, bs->in_root, bs->in_cells, &bs->in_ncell);
	return 1;
}

static int save_out (FnState *st, uint32_t b)
{
	BlockState *bs = st->bs + b;

	if (!state_diff(st, bs->out, bs->out_use, bs->out_root, bs->out_cells, bs->out_ncell)) return 0;
	state_store(st, bs->out, bs->out_use, bs->out_root, bs->out_cells, &bs->out_ncell);
	return 1;
}

static void add_edge_row (FnState *st, int32_t id, uint32_t reg, uint8_t cell, int64_t off, uint32_t point, uint8_t space, uint8_t before_flag)
{
	uint32_t before = st->d->insert_count;
	int fired;

	if (!cell && defer_ident_redefined(st, id, point + 1, reg)) return;
	fired = add_defer_rows(st, id, reg, cell, off, point, before_flag, space, 1);


	if (fired == 2 || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	add_row(st, id, reg, cell, off, point, before_flag, space);
	if (st->d->insert_count > before)
		st->d->inserts[st->d->insert_count - 1].edge = 1;
}

static int snap_param_cell (FnState *st, BlockState *ps, int32_t id)
{
	for (uint32_t i = 0; i < ps->exit_ncell; i++) {
		Cell *c = ps->exit_cells + i;

		if (!c->dead && (int32_t)c->ident == id
				&& (c->param || (c->space == 1
					&& param_slot_of(st, c->root) >= 0)))
			return 1;
	}
	return 0;
}

static int entry_row_exists (FnState *st, uint32_t b, int32_t id)
{
	uint32_t bstart = st->cfg.blocks[b].start - st->start;

	for (uint32_t i = 0; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && (int32_t)in->ident == id && in->point == bstart)
			return 1;
	}
	return 0;
}

static void edge_deaths (FnState *st, uint32_t b)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		uint32_t lo = blk->start - st->start;
		uint32_t hi = lo + blk->count;
		BlockState *ps = st->bs + p;

		uint8_t before_flag = 1;
		uint32_t point = hi - 1;
		int place_ok;

		if (!blk->reachable || !blk->count) continue;
		place_ok = edge_place_ok(st, p, b, &before_flag);
		if (!place_ok) {
			uint32_t bstart;

			if (st->pred_start[b + 1] - st->pred_start[b] != 1) continue;
			bstart = st->cfg.blocks[b].start - st->start;
			point = bstart;
			before_flag = st->ir->instrs[st->start + bstart].op == IR_LABEL ? 0 : 1;
			place_ok = 1;
		}
		for (uint32_t r = 0; r < st->nn; r++) {
			Repr *er = ps->exit_regs + r;
			int32_t id = er->prov;

			if (id < 0 || er->dead || (li[r >> 6] & (1ull << (r & 63)))) continue;
			if (st->d->idents[id].escaped || st->d->idents[id].in_container
					|| holder_live_in(st, b, id)
					|| entry_row_exists(st, b, id)
					|| snap_param_cell(st, ps, id)
					|| pred_row_exists(st, id, lo, hi))
				continue;
			add_edge_row(st, id, r, 0, 0, point, 0, before_flag);
		}
		for (uint32_t i = 0; i < ps->exit_ncell; i++) {
			Cell *c = ps->exit_cells + i;
			int32_t id = (int32_t)c->ident;

			if (c->dead || (li[c->root >> 6] & (1ull << (c->root & 63)))) continue;
			if (c->param || (c->space == 1 && param_slot_of(st, c->root) >= 0)) continue;
			if (st->d->idents[id].escaped || st->d->idents[id].in_container
					|| holder_live_in(st, b, id)
					|| entry_row_exists(st, b, id)
					|| snap_param_cell(st, ps, id)
					|| pred_row_exists(st, id, lo, hi))
				continue;
			add_edge_row(st, id, c->root, 1, c->off, point, c->space, before_flag);
		}
	}
}

static void may_dead_scan (FnState *st, uint32_t b)
{
	uint32_t first = CFG_NO_BLOCK;

	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1]; i++) {
		uint32_t p = st->preds[i];

		if (st->cfg.blocks[p].reachable && st->processed[p]) {
			first = p;
			break;
		}
	}
	if (first == CFG_NO_BLOCK) return;
	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1]; i++) {
		uint32_t p = st->preds[i];

		if (p == first || !st->cfg.blocks[p].reachable || !st->processed[p]) continue;
		Repr *base = (st->bs + first)->exit_regs;
		Repr *other = (st->bs + p)->exit_regs;
		for (uint32_t r = 0; r < st->nn; r++) {
			int32_t id1 = base[r].prov >= 0 ? base[r].prov : base[r].derived;
			int32_t id2 = other[r].prov >= 0 ? other[r].prov : other[r].derived;

			if (id1 >= 0 && id1 == id2 && base[r].dead != other[r].dead) {
				st->d->idents[id1].may_released = 1;
				st->d->idents[id1].released = 0;
				st->d->idents[id1].escaped = 1;
				if (st->regs[r].prov < 0) {
					st->regs[r].prov = id1;
					st->regs[r].dead = 0;
				}
				st->regs[r].may_dead = 1;
			}
		}
	}
}

static int merge_in (FnState *st, uint32_t b)
{
	uint32_t first = CFG_NO_BLOCK;

	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1]; i++) {
		uint32_t p = st->preds[i];

		if (st->cfg.blocks[p].reachable && st->processed[p]) {
			first = p;
			break;
		}
	}
	if (first == CFG_NO_BLOCK) return -1;
	load_pred(st, first);
	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1]; i++) {
		uint32_t p = st->preds[i];

		if (p == first || !st->cfg.blocks[p].reachable || !st->processed[p])
			continue;
		merge_pred(st, b, p);
	}
	may_dead_scan(st, b);
	entry_deaths(st, b);
	if (st->record) edge_deaths(st, b);
	filter_live_in(st, b);
	return save_in(st, b);
}

static void run_block (FnState *st, uint32_t b)
{
	CfgBlock *blk = st->cfg.blocks + b;
	BlockState *bs = st->bs + b;

	memcpy(st->regs, bs->in, sizeof(Repr) * st->nn);
	memcpy(st->use_k, bs->in_use, sizeof(uint32_t) * st->nn);
	memcpy(st->root_init, bs->in_root, sizeof(int32_t) * st->nn);
	memcpy(st->cells, bs->in_cells, sizeof(Cell) * bs->in_ncell);
	st->ncell = bs->in_ncell;
	st->bstart = blk->start - st->start;
	st->bend = st->bstart + blk->count;
	st->arg_n = 0;
	for (uint32_t k = st->bstart; k < st->bend; k++) analyze_instr(st, k);
	memcpy(bs->exit_regs, st->regs, sizeof(Repr) * st->nn);
	memcpy(bs->exit_cells, st->cells, sizeof(Cell) * st->ncell);
	bs->exit_ncell = st->ncell;
	block_exit(st, b);
}

static void solve_fn (FnState *st)
{
	int again = 1;

	while (again) {
		again = 0;
		for (uint32_t b = 0; b < st->block_n; b++) {
			if (!st->cfg.blocks[b].reachable) continue;
			int merged = b ? merge_in(st, b) : 0;

			if (merged < 0) continue;
			again |= merged;
			run_block(st, b);
			again |= save_out(st, b);
			st->processed[b] = 1;
		}
	}
}

static void record_fn (FnState *st)
{
	st->record = 1;
	for (uint32_t b = 0; b < st->block_n; b++) {
		if (!st->cfg.blocks[b].reachable) continue;
		if (b && merge_in(st, b) < 0) continue;
		run_block(st, b);
	}
	st->record = 0;
}

static void build_preds (FnState *st)
{
	uint32_t nb = st->block_n;
	uint32_t *cnt = alloc_bytes(st->ir, sizeof(uint32_t) * nb);

	for (uint32_t b = 0; b < nb; b++) {
		CfgBlock *blk = st->cfg.blocks + b;

		for (uint32_t k = 0; k < blk->succ_count; k++) cnt[blk->succ[k]]++;
	}
	st->pred_start = arena_alloc(st->ir->arena, sizeof(uint32_t) * (nb + 1));
	st->pred_start[0] = 0;
	for (uint32_t b = 0; b < nb; b++)
		st->pred_start[b + 1] = st->pred_start[b] + cnt[b];
	uint32_t total = st->pred_start[nb];

	st->preds = arena_alloc(st->ir->arena, sizeof(uint32_t) * (total ? total : 1));
	memcpy(cnt, st->pred_start, sizeof(uint32_t) * nb);
	for (uint32_t b = 0; b < nb; b++) {
		CfgBlock *blk = st->cfg.blocks + b;

		for (uint32_t k = 0; k < blk->succ_count; k++)
			st->preds[cnt[blk->succ[k]]++] = b;
	}
}

static void alloc_block (FnState *st, uint32_t b)
{
	IR *ir = st->ir;
	uint32_t n = st->nn;
	BlockState *bs = st->bs + b;

	bs->in = arena_alloc(ir->arena, sizeof(Repr) * n);
	bs->out = arena_alloc(ir->arena, sizeof(Repr) * n);
	bs->in_use = arena_alloc(ir->arena, sizeof(uint32_t) * n);
	bs->out_use = arena_alloc(ir->arena, sizeof(uint32_t) * n);
	bs->in_root = arena_alloc(ir->arena, sizeof(int32_t) * n);
	bs->out_root = arena_alloc(ir->arena, sizeof(int32_t) * n);
	bs->in_cells = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
	bs->out_cells = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
	bs->exit_regs = arena_alloc(ir->arena, sizeof(Repr) * n);
	bs->exit_cells = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
	init_state(st, bs->in, bs->in_use, bs->in_root);
	init_state(st, bs->out, bs->out_use, bs->out_root);
}

static int alloc_states (FnState *st)
{
	IR *ir = st->ir;
	uint64_t bytes = (uint64_t)st->block_n * st->nn
			* (2 * sizeof(Repr) + 2 * sizeof(uint32_t) + 2 * sizeof(int32_t));

	if (bytes > STATE_CAP) return 0;
	st->bs = alloc_bytes(ir, sizeof(BlockState) * st->block_n);
	st->processed = alloc_bytes(ir, st->block_n);
	st->regs = arena_alloc(ir->arena, sizeof(Repr) * st->nn);
	st->use_k = arena_alloc(ir->arena, sizeof(uint32_t) * st->nn);
	st->root_init = arena_alloc(ir->arena, sizeof(int32_t) * st->nn);
	st->root_ids = alloc_minus1(ir, st->nn);
	st->root_gen = alloc_bytes(ir, sizeof(uint32_t) * st->nn);
	st->heap_at = alloc_minus1(ir, st->count);
	st->block_of = alloc_bytes(ir, sizeof(uint32_t) * st->count);
	st->seen = alloc_bytes(ir, st->block_n);
	st->stk = arena_alloc(ir->arena, sizeof(uint32_t) * st->block_n);
	st->cells = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
	st->args = alloc_bytes(ir, sizeof(Pending) * st->count);
	st->ret_stride = st->d->ret_stride_max;
	if (st->ret_stride < fn_ret_count(ir, st->fn))
		st->ret_stride = fn_ret_count(ir, st->fn);
	if (!st->ret_stride) st->ret_stride = 1;
	st->cell_ids = alloc_minus1(ir, st->count * st->ret_stride);
	for (uint32_t r = 0; r < st->nn; r++) {
		TypeId t = st->fn->reg_types[r];
		uint32_t leaves = 1;

		if (type_kind(t) != TK_ARRAY) continue;
		while (type_kind(t) == TK_ARRAY) {
			leaves *= types[t].count ? types[t].count : 1;
			t = types[t].base;
		}
		if (type_kind(t) == TK_CLASS && leaves > st->elem_stride)
			st->elem_stride = leaves;
	}
	if (!st->elem_stride) st->elem_stride = 1;
	st->elem_ids = alloc_minus1(ir, st->nn * st->elem_stride);
	st->field_cap = 64;
	while (st->field_cap < st->nn * 2 + 16) st->field_cap *= 2;
	st->field_ids = alloc_minus1(ir, st->field_cap);
	st->field_roots = alloc_bytes(ir, sizeof(uint32_t) * st->field_cap);
	st->field_offs = arena_alloc(ir->arena, sizeof(int64_t) * st->field_cap);
	st->dyn_ids = alloc_minus1(ir, st->nn ? st->nn : 1);
	st->dyn_state = alloc_bytes(ir, st->nn ? st->nn : 1);
	st->pcell_stride = 1;
	for (uint32_t i = 0; i < ir->fn_count; i++)
		if (ir->fns[i].param_count > st->pcell_stride)
			st->pcell_stride = ir->fns[i].param_count;
	st->pcell_ids = alloc_minus1(ir, st->count * st->pcell_stride);
	st->defer_at = alloc_minus1(ir, st->count ? st->count : 1);
	st->defer_id_at = alloc_minus1(ir, st->count ? st->count : 1);
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].fn == st->fidx) st->defer_n++;
	if (st->defer_n) {
		uint32_t slot = 0;

		st->defer_list = alloc_bytes(ir, sizeof(uint32_t) * st->defer_n);
		st->snap_ident = alloc_minus1(ir, st->defer_n);
		st->snap_gen = alloc_bytes(ir, sizeof(uint32_t) * st->defer_n);
		st->snap_done = alloc_bytes(ir, st->defer_n);
		st->snap_regs = alloc_bytes(ir, sizeof(Repr *) * st->defer_n);
		st->snap_use = alloc_bytes(ir, sizeof(uint32_t *) * st->defer_n);
		st->snap_roots = alloc_bytes(ir, sizeof(int32_t *) * st->defer_n);
		st->snap_cells = alloc_bytes(ir, sizeof(Cell *) * st->defer_n);
		st->snap_ncell = alloc_bytes(ir, sizeof(uint32_t) * st->defer_n);
		for (uint32_t i = 0; i < ir->defer_count; i++) {
			uint32_t rel;

			if (ir->defers[i].fn != st->fidx) continue;
			st->defer_list[slot] = i;
			rel = ir->defers[i].body_start - st->start;
			if (rel > 0 && rel <= st->count) st->defer_at[rel - 1] = (int32_t)slot;
			st->snap_regs[slot] = arena_alloc(ir->arena, sizeof(Repr) * st->nn);
			st->snap_use[slot] = arena_alloc(ir->arena, sizeof(uint32_t) * st->nn);
			st->snap_roots[slot] = arena_alloc(ir->arena, sizeof(int32_t) * st->nn);
			st->snap_cells[slot] = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
			slot++;
		}
	}
	init_state(st, st->regs, st->use_k, st->root_init);
	for (uint32_t b = 0; b < st->block_n; b++) alloc_block(st, b);
	if (st->fn->sret != NO_REG && st->fn->sret < st->nn)
		st->bs[0].in[st->fn->sret].alias = ALIAS_SRET;
	return 1;
}

static void setup_cfg (FnState *st)
{
	Cfg *cfg = &st->cfg;
	IR *ir = st->ir;
	IRFn *fn = st->fn;

	cfg_label_span(ir, fn, &cfg->lbase, &cfg->lcount);
	uint32_t labels = cfg->lcount ? cfg->lcount : 1;

	cfg->blocks = arena_alloc(ir->arena, sizeof(CfgBlock) * fn->count);
	cfg->lmap = arena_alloc(ir->arena, sizeof(uint32_t) * labels);
	cfg->lrefs = arena_alloc(ir->arena, sizeof(uint32_t) * labels);
	cfg->work = arena_alloc(ir->arena, sizeof(uint32_t) * fn->count);
	memset(cfg->lmap, 0xFF, sizeof(uint32_t) * labels);
	cfg_fill_blocks(ir->arena, ir, fn, cfg->blocks, &cfg->block_count);
	cfg_build_lmap(ir, cfg);
	cfg_build_edges(ir, cfg);
	cfg_mark_reachable(cfg);
	st->block_n = cfg->block_count;
	uint32_t words = (st->nn + 63) / 64;
	uint64_t *live = arena_alloc(ir->arena, sizeof(uint64_t) * st->block_n * words);
	uint64_t *tmp = arena_alloc(ir->arena, sizeof(uint64_t) * words);

	cfg_live_solve_full(ir, cfg, live, tmp, words);
}

static void set_ret_class (FnState *st)
{
	IR *ir = st->ir;

	if (st->fn->decl == NO_NODE || st->fn->decl >= ir->ast->count) return;
	ASTNode *decl = ir->ast->nodes + st->fn->decl;

	if (decl->child == NO_NODE) return;
	uint32_t ret = ir->ast->nodes[decl->child].next_bro;

	if (ret != NO_NODE)
		st->ret_class = type_kind(ir->ast->nodes[ret].data_type) == TK_CLASS;
}

static int fn_eligible (Destroyer *d, uint32_t f)
{
	IRFn *fn = d->ir->fns + f;

	if (fn->is_extern || fn->is_destroy || fn->count < 2) return 0;
	if (fn->reg_count == 0) return 0;
	if (d->defer_mode == DESTROY_BLOCK)
		for (uint32_t i = 0; i < d->ir->defer_count; i++)
			if (d->ir->defers[i].fn == f) return 0;
	return 1;
}

static void setup_params (FnState *st, int summary)
{
	st->param_n = st->fn->param_count;
	st->param_ids = alloc_minus1(st->ir, st->param_n);
	st->param_regs = (uint32_t *)alloc_minus1(st->ir, st->param_n);
	st->param_pointee_ids = alloc_minus1(st->ir, st->param_n);
	for (uint32_t k = 0; k < cfg_entry_len(st->ir, st->fn); k++) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->op != IR_PARAM || in->dst == st->fn->sret) continue;
		if (in->target >= st->param_n || type_kind(in->data_type) != TK_PTR)
			continue;
		uint32_t slot = in->target;

		st->param_regs[slot] = in->dst;
		int own = st->fn->param_releases && slot < st->fn->param_count
				&& st->fn->param_releases[slot];
		int hoist = st->fn->hoist_escape_valid
				&& slot == st->fn->hoist_escape_arg;

		if (!summary && !own && !hoist) continue;
		int32_t id = new_ident(st, IDENT_PARAM, k, in->dst);

		if (id < 0) continue;
		st->param_ids[slot] = id;
		if (own || hoist) {
			Ident *p = st->d->idents + id;
			TypeId base = types[in->data_type].base;
			uint32_t sym = type_kind(base) == TK_CLASS
					? class_destroy_sym(st->d, base) : NO_SYMBOL;

			p->owned = 1;
			p->release_sym = own ? st->fn->param_releases[slot]
					: st->fn->hoist_release_sym;
			if (sym != NO_SYMBOL) {
				p->inited = 1;
				p->destroy_sym = sym;
			}
		}
	}
}

static void setup_ret (FnState *st)
{
	uint32_t ret = fn_ret_node(st->ir, st->fn);
	uint32_t n = 1;

	st->summary = 1;
	if (ret == NO_NODE) n = 0;
	else for (uint32_t c = st->ir->ast->nodes[ret].child; c != NO_NODE;
			c = st->ir->ast->nodes[c].next_bro) n++;
	st->ret_n = n;
	st->ret_ids = alloc_minus1(st->ir, n ? n : 1);
	st->ret_pointee_ids = alloc_minus1(st->ir, n ? n : 1);
	st->ret_offs = alloc_bytes(st->ir, sizeof(uint32_t) * (n ? n : 1));
	for (uint32_t i = 0; i < n; i++)
		st->ret_offs[i] = ret_off(st->ir, ret, i);
}

static uint8_t ident_effect (const Ident *p)
{
	if (p->escaped) return IR_EFFECT_ESCAPE;
	if (p->may_released) return IR_EFFECT_ESCAPE;
	if (p->released) return IR_EFFECT_RELEASED;
	if (p->dropped) return IR_EFFECT_DROPPED;
	if (p->inited) return IR_EFFECT_REINIT;
	return IR_EFFECT_NONE;
}

static uint8_t ret_effect_from (FnState *st, int32_t id, const char **release)
{
	if (id < 0) return IR_RET_NONE;
	Ident *p = st->d->idents + id;

	if (p->kind != IDENT_HEAP || !p->owned) return IR_RET_NONE;
	if (p->inited && p->destroy_sym != NO_SYMBOL) return IR_RET_DELETE;
	*release = p->release_sym;
	return IR_RET_RELEASE;
}

static int write_slot_release (FnState *st, uint32_t i, const char *release)
{
	IRFn *fn = st->fn;

	if (st->ret_n > 1 && !fn->ret_releases)
		fn->ret_releases = arena_alloc(st->ir->arena, sizeof(char *) * st->ret_n);
	const char **slot = st->ret_n > 1 ? fn->ret_releases + i : &fn->ret_release;

	if (*slot == release) return 0;
	*slot = release;
	return 1;
}

static int pointee_ptr_like (TypeId t)
{
	switch (type_kind(type_repr(t)))
	{
	case TK_PTR: case TK_SLICE: case TK_ARRAY: return 1;
	default: return 0;
	}
}

static void ensure_param_cells_inf (FnState *st, IRFn *fn)
{
	if (fn->param_cell) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_cell = arena_alloc(st->ir->arena, n);
	fn->param_cell_type = arena_alloc(st->ir->arena, sizeof(TypeId) * n);
	fn->param_cell_release = arena_alloc(st->ir->arena, sizeof(char *) * n);
	memset(fn->param_cell, 0, n);
	memset(fn->param_cell_type, 0, sizeof(TypeId) * n);
	memset(fn->param_cell_release, 0, sizeof(char *) * n);
}

static void ensure_ret_cells_inf (FnState *st, IRFn *fn, uint32_t n)
{
	if (fn->ret_cell) return;
	fn->ret_cell = arena_alloc(st->ir->arena, n ? n : 1);
	fn->ret_cell_release = arena_alloc(st->ir->arena, sizeof(char *) * (n ? n : 1));
	memset(fn->ret_cell, 0, n ? n : 1);
	memset(fn->ret_cell_release, 0, sizeof(char *) * (n ? n : 1));
}

static int infer_param_cells (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	if (!st->param_pointee_ids || !st->param_regs) return 0;
	for (uint32_t slot = 0; slot < st->param_n; slot++) {
		int32_t id = st->param_pointee_ids[slot];
		uint32_t reg = st->param_regs[slot];

		if (id < 0 || reg >= st->nn) continue;
		if (fn->param_annot && slot < fn->param_count
				&& (fn->param_annot[slot] & IR_PARAM_CELL)) continue;
		TypeId t = fn->reg_types[reg];

		if (type_kind(t) != TK_PTR) continue;
		TypeId pointee = types[t].base;

		if (!pointee_ptr_like(pointee)) continue;
		Ident *p = st->d->idents + id;
		uint8_t kind = 0;
		const char *rel = NULL;

		if (p->released) kind = 1;
		else if (p->owned && !p->escaped && !p->dropped) {
			kind = 2;
			rel = p->release_sym;
		} else continue;
		ensure_param_cells_inf(st, fn);
		if (fn->param_cell[slot] != kind) {
			fn->param_cell[slot] = kind;
			changed = 1;
		}
		if (kind == 2) {
			if (fn->param_cell_type[slot] != pointee) {
				fn->param_cell_type[slot] = pointee;
				changed = 1;
			}
			if (fn->param_cell_release[slot] != rel) {
				fn->param_cell_release[slot] = rel;
				changed = 1;
			}
		}
	}
	return changed;
}

static const char *defer_ret_release (FnState *st, int32_t id)
{
	if (id < 0) return NULL;
	for (uint32_t slot = 0; slot < st->defer_n; slot++) {
		if (st->snap_ident[slot] != id) continue;
		IRDefer *df = st->ir->defers + st->defer_list[slot];
		if (!df->smart || !df->returns_value) continue;
		const char *name = defer_release_name(st->d, st->defer_list[slot]);
		if (name) return name;
	}
	return NULL;
}

static uint8_t ret_join_effect (FnState *st, uint32_t slot, int pointee,
		const char **release)
{
	int64_t *list = pointee ? st->ret_plist : st->ret_list;
	uint32_t n = pointee ? st->ret_plist_n : st->ret_list_n;
	uint8_t eff = IR_RET_NONE;
	const char *rel = NULL;
	int seen = 0;

	for (uint32_t k = 0; k < n; k++) {
		int32_t id;
		const char *r2 = NULL;
		uint8_t e2;

		if ((uint32_t)(list[k] >> 32) != slot + 1) continue;
		id = (int32_t)(uint32_t)list[k];
		if (id < 0) return IR_RET_NONE;
		e2 = ret_effect_from(st, id, &r2);
		if (e2 == IR_RET_NONE) return IR_RET_NONE;
		if (!seen) {
			eff = e2;
			rel = r2;
			seen = 1;
		} else if (e2 != eff || !release_same(rel, r2)) return IR_RET_NONE;
	}
	if (!seen) return IR_RET_NONE;
	*release = rel;
	return eff;
}

static int write_ret_effects (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	for (uint32_t i = 0; i < st->ret_n; i++) {
		uint8_t eff = IR_RET_NONE;
		const char *release = NULL;
		TypeId t = fn_ret_type_at(st->ir, fn, i);

		if (fn->ret_annot && i < (fn->ret_count > 1 ? fn->ret_count : 1)
				&& fn->ret_annot[i]) continue;
		int32_t pid = st->ret_pointee_ids ? st->ret_pointee_ids[i] : -1;
		int inferred_cell = 0;

		if (pid >= 0 && type_kind(type_repr(t)) == TK_PTR
				&& pointee_ptr_like(types[type_repr(t)].base)) {
			Ident *p = st->d->idents + pid;

			if (p->owned && !p->escaped && !p->released && !p->dropped) {
				ensure_ret_cells_inf(st, fn, st->ret_n > 1 ? st->ret_n : 1);
				if (!fn->ret_cell[i]) {
					fn->ret_cell[i] = 1;
					changed = 1;
				}
				if (fn->ret_cell_release[i] != p->release_sym) {
					fn->ret_cell_release[i] = p->release_sym;
					changed = 1;
				}
				inferred_cell = 1;
			}
		}
		if (pid == -2 && type_kind(type_repr(t)) == TK_PTR
				&& pointee_ptr_like(types[type_repr(t)].base)) {
			const char *prel = NULL;
			uint8_t peff = ret_join_effect(st, i, 1, &prel);

			if (peff == IR_RET_RELEASE || peff == IR_RET_DELETE) {
				ensure_ret_cells_inf(st, fn, st->ret_n > 1 ? st->ret_n : 1);
				if (!fn->ret_cell[i]) {
					fn->ret_cell[i] = 1;
					changed = 1;
				}
				if (fn->ret_cell_release[i] != prel) {
					fn->ret_cell_release[i] = prel;
					changed = 1;
				}
				inferred_cell = 1;
			}
		}
		const char *drel = defer_ret_release(st, st->ret_ids[i]);

		if (drel) {
			eff = IR_RET_RELEASE;
			release = drel;
		} else if (!inferred_cell && st->ret_n == 1 && type_kind(t) == TK_CLASS)
			eff = IR_RET_DROP;
		else if (!inferred_cell && st->ret_ids[i] >= 0)
			eff = ret_effect_from(st, st->ret_ids[i], &release);
		else if (!inferred_cell && st->ret_ids[i] == RET_CONFLICT)
			eff = ret_join_effect(st, i, 0, &release);
		if (st->ret_n == 1) {
			if (fn->ret_effect != eff) {
				fn->ret_effect = eff;
				changed = 1;
			}
			changed |= write_slot_release(st, i, release);
			continue;
		}
		if (!fn->ret_effects) {
			fn->ret_effects = arena_alloc(st->ir->arena, st->ret_n);
			memset(fn->ret_effects, IR_RET_NONE, st->ret_n);
			fn->ret_count = (uint8_t)st->ret_n;
			changed = 1;
		}
		if (fn->ret_effects[i] != eff) {
			fn->ret_effects[i] = eff;
			changed = 1;
		}
		changed |= write_slot_release(st, i, release);
	}
	return changed;
}

static void warn_contract (FnState *st, ASTNode *pn, uint32_t slot, uint8_t inferred)
{
	IRFn *fn = st->fn;
	uint8_t ann = fn->param_effects[slot];
	const char *rel = fn->param_releases ? fn->param_releases[slot] : NULL;
	const char *def = st->ir->dealloc_fn != NO_REG
			? st->ir->fns[st->ir->dealloc_fn].sym : "free";

	if (rel || ann == inferred || (pn->len && pn->str && pn->str[0] == '_')) return;
	if (ann == IR_EFFECT_NONE && inferred == IR_EFFECT_ESCAPE)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'borrow' but the value escapes",
				(int)pn->len, pn->str, (int)fn->len, fn->name);
	else if (ann == IR_EFFECT_NONE)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'borrow' but the body %s it",
				(int)pn->len, pn->str, (int)fn->len, fn->name,
				inferred == IR_EFFECT_DROPPED ? "drops" : "releases");
	else if (rel && strcmp(rel, def) != 0)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'own(%s)' but the body does not release it",
				(int)pn->len, pn->str, (int)fn->len, fn->name, rel);
	else if (rel)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'own' but the body does not release it",
				(int)pn->len, pn->str, (int)fn->len, fn->name);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'consume' but the body does not release it",
				(int)pn->len, pn->str, (int)fn->len, fn->name);
}

static void check_contract_param (FnState *st, ASTNode *pn, uint32_t slot)
{
	IRFn *fn = st->fn;

	if (!(pn->flags & NODE_FLAG_SELF) && slot < fn->param_count && fn->param_annot
			&& (fn->param_annot[slot] & IR_PARAM_ANNOTATED)
			&& !(fn->param_annot[slot] & IR_PARAM_WARNED)) {
		fn->param_annot[slot] |= IR_PARAM_WARNED;
		if (slot < st->param_n && st->param_ids[slot] >= 0)
			warn_contract(st, pn, slot,
					ident_effect(st->d->idents + st->param_ids[slot]));
	}
	if (!(pn->flags & NODE_FLAG_SELF) && slot < fn->param_count
			&& fn->param_cell && fn->param_cell[slot] == 3 && fn->param_annot
			&& (fn->param_annot[slot] & IR_PARAM_CELL)
			&& !(fn->param_annot[slot] & IR_PARAM_WARNED)
			&& st->param_pointee_ids && slot < st->param_n
			&& st->param_pointee_ids[slot] >= 0) {
		Ident *p = st->d->idents + st->param_pointee_ids[slot];

		fn->param_annot[slot] |= IR_PARAM_WARNED;
		if (!(pn->len && pn->str && pn->str[0] == '_')
				&& (p->escaped || p->released || p->dropped))
			error_report(st->d->sema->err, ERR_WARNING,
					(ErrorLoc){ pn->line, pn->col, 1 },
					"parameter '%.*s' of '%.*s' is declared 'ptr borrow'"
					" but the body %s the pointee",
					(int)pn->len, pn->str, (int)fn->len, fn->name,
					p->escaped ? "escapes" : (p->released ? "releases" : "drops"));
	}
}

static const char *contract_defer_expl (FnState *st, IRDefer *df, int *is_param)
{
	IRFn *fn = st->fn;
	const char *expl = NULL;

	*is_param = 0;
	if (st->param_regs && fn->param_releases)
		for (uint32_t pslot = 0; pslot < st->param_n && pslot < fn->param_count; pslot++)
			if (st->param_regs[pslot] == df->var_reg && fn->param_releases[pslot]) {
				expl = fn->param_releases[pslot];
				*is_param = 1;
			}
	if (!expl && fn->ret_annot && df->ret_slot < (fn->ret_count > 1 ? fn->ret_count : 1)
			&& fn->ret_annot[df->ret_slot])
		expl = fn->ret_count > 1
				? (fn->ret_releases ? fn->ret_releases[df->ret_slot] : NULL)
				: fn->ret_release;
	return expl;
}

static void check_contract_defer (FnState *st, uint32_t idx)
{
	IRFn *fn = st->fn;
	IRDefer *df = st->ir->defers + idx;
	int is_param = 0;

	if (!df->smart || !df->returns_value || df->warned) return;
	const char *deduced = defer_release_name(st->d, idx);
	if (!deduced && fn->is_pub) deduced = defer_syn_name(st->d, idx, df);
	if (!deduced) return;
	const char *expl = contract_defer_expl(st, df, &is_param);
	if (!expl || strcmp(expl, deduced) == 0) return;
	df->warned = 1;
	if (df->var_name && df->var_name[0] == '_') return;

	if (is_param) error_report(st->d->sema->err, ERR_WARNING,
			(ErrorLoc){ df->line, df->col, df->var_len },
			"parameter '%.*s' of '%.*s' is declared 'own(%s)'"
			" but a 'defer (%.*s)' releases it with '%s'",
			(int)df->var_len, df->var_name, (int)fn->len, fn->name, expl,
			(int)df->var_len, df->var_name, deduced);
	else error_report(st->d->sema->err, ERR_WARNING,
			(ErrorLoc){ df->line, df->col, df->var_len },
			"return of '%.*s' is declared 'own(%s)'"
			" but a 'defer (%.*s)' releases it with '%s'",
			(int)fn->len, fn->name, expl,
			(int)df->var_len, df->var_name, deduced);
}

static void check_contracts (FnState *st)
{
	IRFn *fn = st->fn;
	ASTNode *args;
	uint32_t slot = 0;

	if (fn->decl == NO_NODE || fn->decl >= st->ir->ast->count)
		return;
	args = st->ir->ast->nodes + st->ir->ast->nodes[fn->decl].child;
	for (uint32_t p = args->child; p != NO_NODE; p = st->ir->ast->nodes[p].next_bro) {
		ASTNode *pn = st->ir->ast->nodes + p;
		uint32_t eight = struct_eightbytes(pn->data_type);

		check_contract_param(st, pn, slot);
		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
	}
	for (uint32_t s = 0; s < st->defer_n; s++)
		check_contract_defer(st, st->defer_list[s]);
}

static int write_field_records (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = fn->field_rec_count != st->frec_n;
	uint32_t n = st->frec_n ? st->frec_n : 1;

	if (!changed)
		for (uint32_t i = 0; i < st->frec_n; i++)
			if (fn->field_rec_kind[i] != st->frec_kind[i]
					|| fn->field_rec_slot[i] != st->frec_slot[i]
					|| fn->field_rec_off[i] != st->frec_off[i]
					|| fn->field_rec_type[i] != st->frec_type[i])
				changed = 1;
	if (!changed) return 0;
	fn->field_rec_kind = arena_alloc(st->ir->arena, sizeof(uint8_t) * n);
	fn->field_rec_slot = arena_alloc(st->ir->arena, sizeof(uint32_t) * n);
	fn->field_rec_off = arena_alloc(st->ir->arena, sizeof(int64_t) * n);
	fn->field_rec_type = arena_alloc(st->ir->arena, sizeof(TypeId) * n);
	fn->field_rec_release = arena_alloc(st->ir->arena, sizeof(char *) * n);
	fn->field_rec_destroy = arena_alloc(st->ir->arena, sizeof(uint32_t) * n);
	for (uint32_t i = 0; i < st->frec_n; i++) {
		fn->field_rec_kind[i] = st->frec_kind[i];
		fn->field_rec_slot[i] = st->frec_slot[i];
		fn->field_rec_off[i] = st->frec_off[i];
		fn->field_rec_type[i] = st->frec_type[i];
		fn->field_rec_release[i] = st->frec_release[i];
		fn->field_rec_destroy[i] = st->frec_destroy[i];
	}
	fn->field_rec_count = st->frec_n;
	return 1;
}

static int write_summary (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	if (!fn->has_effects) {
		fn->effect_count = fn->param_count;
		fn->param_effects = arena_alloc(st->ir->arena,
				fn->effect_count ? fn->effect_count : 1);
		memset(fn->param_effects, IR_EFFECT_NONE,
				fn->effect_count ? fn->effect_count : 1);
		fn->has_effects = 1;
		changed = 1;
	}
	{
		int alias_ok = 0;
		uint16_t alias_arg = 0;

		if (st->ret_n == 1 && st->ret_ids && st->ret_ids[0] >= 0)
			for (uint32_t slot = 0; slot < st->param_n; slot++)
				if (st->param_ids[slot] == st->ret_ids[0]) {
					alias_ok = 1;
					alias_arg = (uint16_t)slot;
				}
		if (alias_ok != fn->ret_alias_valid || (alias_ok && alias_arg != fn->ret_alias_arg))
			changed = 1;
		fn->ret_alias_valid = (uint8_t)alias_ok;
		fn->ret_alias_arg = alias_arg;
	}
	for (uint32_t slot = 0; slot < fn->effect_count; slot++) {
		uint8_t eff = IR_EFFECT_NONE;

		if (fn->param_annot && slot < fn->param_count
				&& (fn->param_annot[slot] & IR_PARAM_ANNOTATED)) continue;
		if (slot < st->param_n && st->param_ids[slot] >= 0)
			eff = ident_effect(st->d->idents + st->param_ids[slot]);
		if (fn->ret_alias_valid && slot == fn->ret_alias_arg)
			eff = IR_EFFECT_ESCAPE;
		if (fn->hoist_escape_valid && slot == fn->hoist_escape_arg)
			eff = IR_EFFECT_ESCAPE;
		if (fn->param_effects[slot] != eff) {
			fn->param_effects[slot] = eff;
			changed = 1;
		}
	}
	if (!fn->has_vararg_effect && fn->decl != NO_NODE
			&& fn->decl < st->ir->ast->count) {
		ASTNode *args = st->ir->ast->nodes + st->ir->ast->nodes[fn->decl].child;

		if (args->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
			fn->vararg_effect = fn->is_extern ? IR_EFFECT_NONE : IR_EFFECT_ESCAPE;
			fn->has_vararg_effect = 1;
		}
	}
	if (st->d->check_contracts) check_contracts(st);
	return write_ret_effects(st) | infer_param_cells(st) | write_field_records(st) | changed;
}

static void seed_body_block (FnState *st, uint32_t slot, uint32_t b)
{
	BlockState *bs = st->bs + b;

	memcpy(bs->in, st->snap_regs[slot], sizeof(Repr) * st->nn);
	memcpy(bs->in_use, st->snap_use[slot], sizeof(uint32_t) * st->nn);
	memcpy(bs->in_root, st->snap_roots[slot], sizeof(int32_t) * st->nn);
	memcpy(bs->in_cells, st->snap_cells[slot], sizeof(Cell) * st->snap_ncell[slot]);
	bs->in_ncell = st->snap_ncell[slot];
}

static void analyze_defer_body (FnState *st, uint32_t slot)
{
	IRDefer *df = st->ir->defers + st->defer_list[slot];
	uint32_t rel;
	uint32_t b0;
	uint32_t b1;
	int again = 1;

	if (!st->snap_done[slot] || !df->body_count) return;
	rel = df->body_start - st->start;
	if (rel >= st->count) return;
	b0 = st->block_of[rel];
	b1 = st->block_of[rel + df->body_count - 1] + 1;
	if (st->snap_ident[slot] >= 0) {
		Ident *p = st->d->idents + st->snap_ident[slot];

		p->released = 0;
		p->escaped = 0;
		p->dropped = 0;
	}
	while (again) {
		again = 0;
		for (uint32_t b = b0; b < b1; b++) {
			if (b == b0) seed_body_block(st, slot, b);
			else {
				int merged = merge_in(st, b);

				if (merged < 0) continue;
				again |= merged;
			}
			run_block(st, b);
			again |= save_out(st, b);
			st->processed[b] = 1;
		}
	}
	if (st->snap_ident[slot] >= 0) {
		Ident *p = st->d->idents + st->snap_ident[slot];

		df->body_releases = p->released;
		df->body_drops = p->dropped;
		df->body_escapes = p->escaped;
		if (!st->summary) {
			p->released = 0;
			p->escaped = 0;
		}
	}
}

static void analyze_defer_bodies (FnState *st)
{
	int saved;

	if (!st->defer_n || st->d->defer_mode == DESTROY_BLOCK) return;
	saved = st->record;
	st->record = 0;
	for (uint32_t s = 0; s < st->defer_n; s++) analyze_defer_body(st, s);
	st->record = saved;
}

static int analyze_body (Destroyer *d, uint32_t f, int summary)
{
	IRFn *fn = d->ir->fns + f;
	FnState st;

	memset(&st, 0, sizeof(st));
	st.d = d;
	st.ir = d->ir;
	st.fn = fn;
	st.fidx = f;
	st.start = fn->start;
	st.count = fn->count;
	st.nn = fn->reg_count;
	st.insert_mark = d->insert_count;
	st.ident_mark = d->ident_count;
	setup_cfg(&st);
	if (!alloc_states(&st)) {
		if (d->cap_warned && f < d->cap_warned_n && !d->cap_warned[f]) {
			uint16_t line = fn->decl != NO_NODE && fn->decl < d->ir->ast->count
					? d->ir->ast->nodes[fn->decl].line : 1;

			d->cap_warned[f] = 1;
			error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
					"function '%.*s' is too large for destruction analysis;"
					" automatic destruction skipped", (int)fn->len, fn->name);
		}
		return 0;
	}
	build_preds(&st);
	for (uint32_t b = 0; b < st.block_n; b++) {
		uint32_t lo = st.cfg.blocks[b].start - st.start;
		uint32_t hi = lo + st.cfg.blocks[b].count;

		for (uint32_t k = lo; k < hi; k++) st.block_of[k] = b;
	}
	set_ret_class(&st);
	setup_params(&st, summary);
	scan_fnptrs(&st);
	if (summary) setup_ret(&st);
	if (!summary)
		for (uint32_t i = 0; i < d->ir->defer_count; i++)
			if (d->ir->defers[i].fn == f) {
				d->ir->defers[i].fired = 0;
				d->ir->defers[i].snap_seen = 0;
				d->ir->defers[i].snap_id = NO_REG;
			}
	solve_fn(&st);
	analyze_defer_bodies(&st);
	if (summary == 2) {
		write_field_records(&st);
		return 0;
	}
	if (!summary) {
		record_fn(&st);
		return 0;
	}
	return write_summary(&st);
}

int analyze_summary (Destroyer *d, uint32_t f)
{
	return analyze_body(d, f, 1);
}

static int insert_cmp (const void *a, const void *b)
{
	const Insertion *x = a;
	const Insertion *y = b;

	if (x->fn != y->fn) return x->fn < y->fn ? -1 : 1;
	if (x->point != y->point) return x->point < y->point ? -1 : 1;
	if (x->before != y->before) return x->before > y->before ? -1 : 1;
	if (x->birth != y->birth) return x->birth > y->birth ? -1 : 1;
	if ((x->defer != NO_DEFER) != (y->defer != NO_DEFER))
		return x->defer != NO_DEFER ? -1 : 1;
	if (x->defer != NO_DEFER && y->defer != NO_DEFER && x->defer != y->defer)
		return x->defer > y->defer ? -1 : 1;
	return 0;
}

void alloc_ident_table (Destroyer *d)
{
	if (d->idents) return;
	d->ident_cap = d->ir->instr_count + 2 * d->ir->reg_count + 16;
	d->idents = arena_alloc(d->ir->arena, sizeof(Ident) * d->ident_cap);
	d->insert_cap = (d->ir->instr_count + d->ir->reg_count) * 2 + 16;
	d->inserts = arena_alloc(d->ir->arena, sizeof(Insertion) * d->insert_cap);
	d->cap_warned = arena_alloc(d->ir->arena, d->ir->fn_count ? d->ir->fn_count : 1);
	memset(d->cap_warned, 0, d->ir->fn_count ? d->ir->fn_count : 1);
	d->cap_warned_n = d->ir->fn_count;
	for (uint32_t f = 0; f < d->ir->fn_count; f++) {
		uint32_t n = fn_ret_count(d->ir, d->ir->fns + f);

		if (n > d->ret_stride_max) d->ret_stride_max = n;
	}
}

static void add_global_row (Destroyer *d, int32_t id, uint32_t fn, uint32_t point, uint8_t before)
{
	if (d->insert_count >= d->insert_cap) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = fn;
	ins->point = point;
	ins->ident = (uint32_t)id;
	ins->reg = d->idents[id].root;
	ins->birth = d->idents[id].birth;
	ins->off = 0;
	ins->before = before;
	ins->cell = 0;
	ins->global = 1;
	ins->space = 0;
	ins->edge = 0;
	ins->defer = NO_DEFER;
}

static void schedule_private (Destroyer *d, int32_t id)
{
	Ident *p = d->idents + id;
	IRFn *fn = d->ir->fns + p->last_fn;

	if (p->multi || !fn_runs_once(d->ir, p->last_fn)) return;
	if (!ident_owned(p) && !ident_destroy(p)) return;
	for (uint32_t k = 0; k < fn->count; k++) {
		uint8_t op = d->ir->instrs[fn->start + k].op;
		uint8_t prev = k ? d->ir->instrs[fn->start + k - 1].op : IR_NOP;

		if ((op != IR_RET && op != IR_RETHI) || prev == IR_RET
				|| prev == IR_RETHI) continue;
		add_global_row(d, id, p->last_fn, k, 1);
	}
}

static void warn_public_globals (Destroyer *d)
{
	AST *ast = d->ir->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type != NODE_VAR_DEC && n->type != NODE_ARR_DEC) continue;
		if (!(n->flags & NODE_FLAG_PUB) || (n->flags & NODE_FLAG_IMPORTED)) continue;
		if (type_is_const(n->data_type) || (n->len && n->str[0] == '_')) continue;
		Symbol *s = n->sym != NO_SYMBOL ? d->ir->symtab->symbols + n->sym : NULL;
		int32_t gid = s && s->ir_id < d->global_count ? d->global_ids[s->ir_id] : -1;

		if (gid < 0 || !(d->idents[gid].owned || d->idents[gid].inited)) continue;
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ n->line, n->col, n->len },
				"public global '%.*s' is not const; it is not destroyed at module exit",
				(int)n->len, n->str);
	}
}

static int global_is_static (Destroyer *d, uint32_t g)
{
	SymbolTable *tab = d->ir->symtab;

	for (uint32_t i = 0; i < tab->count; i++) {
		Symbol *s = tab->symbols + i;

		if (s->kind == SYMBOL_VAR && s->ir_id == g) return s->is_static;
	}
	return 0;
}

static void schedule_module (Destroyer *d)
{
	if (d->ir->destroy_fn == NO_REG) return;
	uint32_t count = d->ir->fns[d->ir->destroy_fn].count;
	uint32_t point = d->ir->destroy_globs_point;

	if (point >= count) point = count ? count - 1 : 0;
	for (uint32_t i = d->ir->init_order_count; i > 0; i--) {
		uint32_t node = d->ir->init_order[i - 1];
		Symbol *s = d->ir->symtab->symbols + d->ir->ast->nodes[node].sym;

		if (s->depth || s->is_static || s->ir_id >= d->global_count) continue;
		int32_t id = d->global_ids[s->ir_id];

		if (id < 0 || !d->idents[id].module_end) continue;
		add_global_row(d, id, d->ir->destroy_fn, point, 1);
	}
	SymbolTable *tab = d->ir->symtab;

	for (uint32_t i = tab->count; i > 0; i--) {
		Symbol *s = tab->symbols + i - 1;
		int32_t id;

		if (s->kind != SYMBOL_VAR || !s->is_static || s->ir_id >= d->global_count)
			continue;
		id = d->global_ids[s->ir_id];
		if (id >= 0 && d->idents[id].module_end)
			add_global_row(d, id, d->ir->destroy_fn, point, 1);
	}
}

static void finalize_globals (Destroyer *d)
{
	for (uint32_t g = 0; g < d->global_count; g++) {
		int32_t id = d->global_ids[g];
		IRGlobal *gl = d->ir->globals + g;

		if (id < 0) continue;
		Ident *p = d->idents + id;

		if (gl->is_extern || p->escaped || p->released || p->dropped) continue;
		if (global_is_static(d, g)) {
			if (!ident_owned(p) && !ident_destroy(p)) continue;
			gl->owns_heap = p->owned;
			gl->release_sym = p->release_sym;
			p->module_end = 1;
			continue;
		}
		if (!gl->is_pub) {
			schedule_private(d, id);
			continue;
		}
		if (!gl->is_const) continue;
		if (!ident_owned(p) && !ident_destroy(p)) continue;
		gl->owns_heap = p->owned;
		gl->release_sym = p->release_sym;
		p->module_end = 1;
	}
	schedule_module(d);
}

void drop_empty_destroy (Destroyer *d)
{
	IR *ir = d->ir;

	if (ir->destroy_fn == NO_REG || ir->fns[ir->destroy_fn].count > 1) return;
	for (uint32_t i = 0; i < d->insert_count; i++)
		if (d->inserts[i].fn == ir->destroy_fn) return;
	if (ir->destroy_all_fn != NO_REG && ir->destroy_all_fn == ir->fn_count - 1
			&& ir->destroy_fn == ir->fn_count - 2) {
		const char *dsym = ir->fns[ir->destroy_fn].sym;
		size_t dlen = strlen(dsym);

		ir->instr_count = ir->fns[ir->destroy_fn].start;
		ir->fn_count -= 2;
		if (ir->global_count) {
			IRGlobal *g = ir->globals + ir->global_count - 1;

			if (g->len == dlen + 5 && !memcmp(g->name, dsym, dlen))
				ir->global_count--;
		}
	} else if (ir->destroy_fn == ir->fn_count - 1) {
		ir->instr_count = ir->fns[ir->destroy_fn].start;
		ir->fn_count--;
	}
	ir->destroy_fn = NO_REG;
	ir->destroy_all_fn = NO_REG;
	ir->destroy_globs_point = 0;
}

static void leak_build_rows (Destroyer *d)
{
	IR *ir = d->ir;

	d->ident_has_row = alloc_bytes(ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_has_row, 0, d->ident_count);
	d->ident_special_row = alloc_bytes(ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_special_row, 0, d->ident_count);
	d->ident_has_alias = alloc_bytes(ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_has_alias, 0, d->ident_count);
	d->defer_has_row = alloc_bytes(ir, ir->defer_count ? ir->defer_count : 1);
	memset(d->defer_has_row, 0, ir->defer_count);
	for (uint32_t i = 0; i < d->ident_count; i++)
		if (d->idents[i].alias_of >= 0 && !d->idents[i].dropped)
			d->ident_has_alias[d->idents[i].alias_of] = 1;
	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;

		if (in->ident < d->ident_count) {
			d->ident_has_row[in->ident] = 1;
			if (in->defer != NO_DEFER || in->global || in->edge)
				d->ident_special_row[in->ident] = 1;
		}
		if (in->defer != NO_DEFER && in->defer < ir->defer_count)
			d->defer_has_row[in->defer] = 1;
	}
}

static int leak_defer_row (Destroyer *d, uint32_t idx)
{
	return idx < d->ir->defer_count && d->defer_has_row && d->defer_has_row[idx];
}

static int leak_ident_row (Destroyer *d, int32_t id)
{
	return id >= 0 && (uint32_t)id < d->ident_count && d->ident_has_row
		&& d->ident_has_row[id];
}

static uint16_t leak_ident_line (Destroyer *d, Ident *p)
{
	IRFn *fn = d->ir->fns + p->fn;

	if (p->birth < fn->count) {
		uint16_t line = d->ir->instrs[fn->start + p->birth].line;

		if (line) return line;
	}
	if (fn->decl != NO_NODE && fn->decl < d->ir->ast->count)
		return d->ir->ast->nodes[fn->decl].line;
	return 1;
}

static int leak_snap_missed (Destroyer *d, int32_t id)
{
	for (uint32_t i = 0; i < d->ir->defer_count; i++) {
		IRDefer *df = d->ir->defers + i;

		if (df->snap_id == (uint32_t)id && df->smart && df->snap_seen
				&& !df->returns_value && !leak_defer_row(d, i))
			return 1;
	}
	return 0;
}

static int ident_chain_reaches (Destroyer *d, int32_t from, int32_t id)
{
	int32_t x = from;

	while (x >= 0) {
		if (x == id) return 1;
		x = d->idents[x].alias_of;
	}
	return 0;
}

static int leak_ident_emitted (Destroyer *d, int32_t id)
{
	for (uint32_t m = 0; m < d->ident_count; m++) {
		Ident *p = d->idents + m;

		if (!ident_chain_reaches(d, (int32_t)m, id)
				&& !ident_chain_reaches(d, id, (int32_t)m))
			continue;
		if (!ident_owned(p) && !ident_destroy(p) && !ident_pointee(p)
				&& !d->ident_special_row[m])
			continue;
		if (d->ident_has_row[m]) return 1;
	}
	return 0;
}

static int leak_ident_has_alias (Destroyer *d, int32_t id)
{
	return id >= 0 && (uint32_t)id < d->ident_count && d->ident_has_alias[id];
}

static int defer_borrowed_param (Destroyer *d, IRDefer *df)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + df->fn;
	uint32_t slot = NO_REG;

	for (uint32_t k = 0; k < fn->count; k++) {
		IRInstr *in = ir->instrs + fn->start + k;

		if (in->op == IR_PARAM && in->dst == df->var_reg) {
			slot = in->target;
			break;
		}
		if (in->op != IR_PARAM && k > fn->param_count + 2) break;
	}
	if (slot == NO_REG || !fn->has_effects || !fn->param_effects) return 0;
	if (slot >= fn->effect_count) return 0;
	return fn->param_effects[slot] == IR_EFFECT_NONE;
}

static void defer_borrowed_warns (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!df->smart || df->cell_target || !df->snap_seen) continue;
		if (!defer_borrowed_param(d, df)) continue;
		if (df->var_name && df->var_name[0] == '_') continue;
		error_report(d->sema->err, ERR_WARNING,
				(ErrorLoc){ df->line, df->col, df->var_len },
				"'defer (%.*s)' on borrowed parameter '%.*s' runs when the"
				" local handle dies; the value itself is not released"
				" automatically by the compiler",
				(int)df->var_len, df->var_name, (int)df->var_len, df->var_name);
	}
}

static int leak_slice_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line)
{
	if (p->escape_why != ESC_WHY_SLICE || !(p->owned || p->inited)) return 0;
	if (p->warned || (p->name && p->name[0] == '_')) return 0;
	p->warned = 1;
	if (p->name)
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, p->name_len },
				"'%.*s' in '%.*s' holds class elements built through a"
				" dynamic index; their destructors are not inserted"
				" automatically; destroy the elements explicitly before"
				" deleting the slice",
				(int)p->name_len, p->name, (int)fn->len, fn->name);
	else
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
				"class slice in '%.*s' holds elements built through a"
				" dynamic index; their destructors are not inserted"
				" automatically; destroy the elements explicitly before"
				" deleting the slice",
				(int)fn->len, fn->name);
	return 1;
}

static void leak_defer_warns (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!d->leak_report || !df->smart || !df->snap_seen || df->returns_value || leak_defer_row(d, i))
			continue;
		IRFn *fn = ir->fns + df->fn;
		error_report(d->sema->err, ERR_WARNING,
				(ErrorLoc){ df->line, df->col, df->var_len },
				"leak-report: 'defer (%.*s)' in '%.*s' never releases its value",
				(int)df->var_len, df->var_name, (int)fn->len, fn->name);
	}
}

static void leak_cast_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line)
{
	if (p->name)
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, p->name_len },
				"'%.*s' escapes in '%.*s' through a cast that loses its"
				" type ('any'/'ptr void') and will not be released"
				" automatically; free it before the cast or keep the"
				" typed pointer in an 'own(...)' variable",
				(int)p->name_len, p->name, (int)fn->len, fn->name);
	else
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
				"owned value allocated here escapes in '%.*s' through a"
				" cast that loses its type ('any'/'ptr void') and will"
				" not be released automatically; free it before the cast"
				" or keep the typed pointer in an 'own(...)' variable",
				(int)fn->len, fn->name);
}

static void leak_indirect_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line)
{
	if (p->name)
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, p->name_len },
				"'%.*s' escapes in '%.*s' through an indirect call whose"
				" target could not be proven to release it and will not"
				" be released automatically; free it before the call or"
				" annotate the call's targets 'own(...)'",
				(int)p->name_len, p->name, (int)fn->len, fn->name);
	else
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
				"owned value allocated here escapes in '%.*s' through an"
				" indirect call whose target could not be proven to"
				" release it and will not be released automatically; free"
				" it before the call or annotate the call's targets"
				" 'own(...)'",
				(int)fn->len, fn->name);
}

static int leak_warn_seen (Destroyer *d, Ident *p, IRFn *fn, uint16_t line, uint8_t why)
{
	uint64_t key = ((uint64_t)line << 32) | ((uint64_t)(fn - d->ir->fns) << 8)
			| why;
	uint64_t name_key = p->name ? (uint64_t)(uintptr_t)p->name : 0;

	key ^= name_key * 0x9E3779B97F4A7C15ull;
	for (uint32_t i = 0; i < d->warn_key_count; i++)
		if (d->warn_keys[i] == key) return 1;
	if (d->warn_key_count >= d->warn_key_cap) {
		uint32_t cap = d->warn_key_cap ? d->warn_key_cap * 2 : 32;

		d->warn_keys = arena_realloc(d->ir->arena, d->warn_keys,
				sizeof(uint64_t) * d->warn_key_cap, sizeof(uint64_t) * cap);
		d->warn_key_cap = cap;
	}
	d->warn_keys[d->warn_key_count++] = key;
	return 0;
}

static void leak_escape_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line)
{
	if (leak_warn_seen(d, p, fn, line, p->escape_why)) return;
	if (p->escape_why == ESC_WHY_CAST) {
		leak_cast_warn(d, p, fn, line);
		return;
	}
	if (p->escape_why == ESC_WHY_INDIRECT) {
		leak_indirect_warn(d, p, fn, line);
		return;
	}
	if (p->name) error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, p->name_len },
			"'%.*s' escapes in '%.*s' and will not be released"
			" automatically; free it before it escapes or annotate"
			" the destination 'borrow'/'consume'/'own(...)'",
			(int)p->name_len, p->name, (int)fn->len, fn->name);
	else error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
			"owned value allocated here escapes in '%.*s' and will not be"
			" released automatically; free it before it escapes or"
			" annotate the destination 'borrow'/'consume'/'own(...)'",
			(int)fn->len, fn->name);
}

static void leak_ident_warn (Destroyer *d, uint32_t id, Ident *p, IRFn *fn, uint16_t line)
{
	if (d->defer_mode == DESTROY_TRACKED && p->escaped && !p->returned
			&& p->escape_why != ESC_WHY_JOIN
			&& !p->defer_only && (p->owned || p->inited)
			&& !leak_ident_has_alias(d, (int32_t)id)
				&& !leak_ident_emitted(d, (int32_t)id)
				&& !(p->name && p->name[0] == '_'))
		leak_escape_warn(d, p, fn, line);
	else if (d->defer_mode == DESTROY_TRACKED && p->may_released && !p->returned && !p->defer_only
			&& (p->owned || p->inited)
			&& !(leak_ident_row(d, (int32_t)id) && ident_owned(p))
			&& !(p->name && p->name[0] == '_')
			&& !leak_warn_seen(d, p, fn, line, 200))
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
				"owned value allocated here is released only on some paths in"
				" '%.*s' and may leak on the others; release it on every path"
				" or on none",
				(int)fn->len, fn->name);
	else if (d->leak_report && p->unproven
			&& !leak_warn_seen(d, p, fn, line, 201))
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
				"leak-report: value in '%.*s' could not be proven released"
				" (analysis gave up); it may leak",
				(int)fn->len, fn->name);
	else if (d->leak_report && ident_owned(p) && !leak_ident_row(d, (int32_t)id)
			&& !leak_snap_missed(d, (int32_t)id))
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
				"leak-report: owned value in '%.*s' is never released",
				(int)fn->len, fn->name);
}

static void leak_report_pass (Destroyer *d)
{
	IR *ir = d->ir;

	if (d->defer_mode == DESTROY_BLOCK) return;
	leak_build_rows(d);
	leak_defer_warns(d);
	defer_borrowed_warns(d);
	for (uint32_t id = 0; id < d->ident_count; id++) {
		Ident *p = d->idents + id;

		if (p->global) {
			if (d->leak_report && p->owned && !p->released && !p->dropped
					&& !leak_ident_row(d, (int32_t)id)
					&& p->root < ir->global_count) {
				IRGlobal *g = ir->globals + p->root;
				uint16_t line = leak_ident_line(d, p);

				error_report(d->sema->err, ERR_WARNING,
						(ErrorLoc){ line, 1, g->len },
						"leak-report: global '%.*s' holds an owned"
						" value that is never released",
						(int)g->len, g->name);
			}
			continue;
		}
		if ((p->released || p->dropped)
				&& p->escape_why != ESC_WHY_SLICE) continue;
		IRFn *fn = ir->fns + p->fn;
		uint16_t line = leak_ident_line(d, p);

		if (leak_slice_warn(d, p, fn, line)) continue;
		leak_ident_warn(d, id, p, fn, line);
	}
}

static void collect_special_records (Destroyer *d)
{
	uint32_t idents = d->ident_count;
	uint32_t inserts = d->insert_count;

	for (uint32_t f = 0; f < d->ir->fn_count; f++) {
		IRFn *fn = d->ir->fns + f;
		uint32_t decl = fn->decl;

		if (fn->is_extern || fn->count < 2 || decl == NO_NODE
				|| decl >= d->ir->ast->count)
			continue;
		if (!(d->ir->ast->nodes[decl].flags
				& (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
			continue;
		analyze_body(d, f, 2);
	}
	d->ident_count = idents;
	d->insert_count = inserts;
}

void analyze_all (Destroyer *d)
{
	alloc_ident_table(d);
	d->ident_count = 0;
	d->insert_count = 0;
	d->global_count = d->ir->global_count;
	d->global_ids = alloc_minus1(d->ir, d->global_count);
	collect_special_records(d);
	for (uint32_t f = 0; f < d->ir->fn_count; f++)
		if (fn_eligible(d, f)) analyze_body(d, f, 0);
	if (d->defer_mode != DESTROY_DEFER_ONLY) {
		finalize_globals(d);
		warn_public_globals(d);
	}
	leak_report_pass(d);
	if (d->insert_count)
		qsort(d->inserts, d->insert_count, sizeof(Insertion), insert_cmp);
	drop_empty_destroy(d);
}
