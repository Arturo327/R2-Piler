#include "destroy/destroy.h"
#include "ir/cfg.h"
#include "ir/internal.h"

#include <stdlib.h>
#include <string.h>

#define ALIAS_SRET (-2)
#define CELL_CAP 64u
#define STATE_CAP (64ull << 20)

#define RET_UNSET (-1)
#define RET_NONE (-2)
#define RET_CONFLICT (-3)
#define RET_MAX 4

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
	uint8_t is_const;
	uint8_t dead;
} Repr;

typedef struct Cell {
	uint32_t root;
	int64_t off;
	uint32_t ident;
	uint32_t use_k;
	uint32_t birth;
	uint8_t dead;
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
	uint32_t param_n;
	int32_t *ret_ids;
	int32_t *cell_ids;
	uint32_t *ret_offs;
	uint32_t ret_n;
	int32_t last_ret_class;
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
	r->is_const = 0;
	r->dead = 0;
}

static int repr_eq (const Repr *a, const Repr *b)
{
	if (a->prov != b->prov || a->derived != b->derived || a->alias != b->alias)
		return 0;
	if (a->alias_off != b->alias_off || a->load_root != b->load_root)
		return 0;
	if (a->load_off != b->load_off || a->is_const != b->is_const) return 0;
	if (a->class_ret != b->class_ret || a->dead != b->dead) return 0;
	if (a->gref != b->gref) return 0;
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
	p->fn = st->fidx;
	p->kind = kind;
	p->birth = k;
	p->last_use = k;
	p->root = root;
	p->destroy_sym = NO_SYMBOL;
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
}

static void escape_root (FnState *st, uint32_t root)
{
	if (st->root_init[root] >= 0) st->d->idents[st->root_init[root]].escaped = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root) st->d->idents[st->cells[i].ident].escaped = 1;
}

static void escape_repr (FnState *st, Repr *r, int32_t *roots)
{
	if (r->prov >= 0) st->d->idents[r->prov].escaped = 1;
	if (r->derived >= 0) st->d->idents[r->derived].escaped = 1;
	if (r->gref >= 0) st->d->idents[r->gref].escaped = 1;
	if (r->alias >= 0 && roots[r->alias] >= 0)
		st->d->idents[roots[r->alias]].escaped = 1;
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
		if (gl->owns_heap) p->needs_free = 1;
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

static uint32_t class_sym_of (Destroyer *d, TypeId t)
{
	if (type_kind(t) == TK_PTR) t = types[t].base;
	if (type_kind(t) != TK_CLASS) return NO_SYMBOL;
	return class_destroy_sym(d, t);
}

static int32_t find_cell (FnState *st, uint32_t root, int64_t off)
{
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && st->cells[i].root == root && st->cells[i].off == off)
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

static void add_row (FnState *st, int32_t id, uint32_t reg, uint8_t cell, int64_t off, uint32_t point, uint8_t before)
{
	Destroyer *d = st->d;

	if (d->insert_count >= d->insert_cap || d->idents[id].kind == IDENT_PARAM) return;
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
}

static void add_insert (FnState *st, Death *dth)
{
	if (!st->record || dth->ident < 0) return;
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
	add_row(st, dth->ident, dth->reg, dth->cell, dth->off, point, before);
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
	if (dth.ident >= 0 && !has_holder(st, dth.ident)) add_insert(st, &dth);
}

static void kill_cell (FnState *st, uint32_t root, int64_t off, uint32_t k)
{
	int32_t at = find_cell(st, root, off);

	if (at < 0) return;
	Death dth = {
		.ident = (int32_t)st->cells[at].ident, .reg = root,
		.off = st->cells[at].off, .use_k = k, .at = k,
		.cell = 1, .before = 1, .owns = 1
	};

	st->ncell--;
	st->cells[at] = st->cells[st->ncell];
	if (!has_holder(st, dth.ident)) add_insert(st, &dth);
}

static void put_cell (FnState *st, uint32_t root, int64_t off, uint32_t ident, uint32_t k)
{
	int32_t at = find_cell(st, root, off);

	if (at < 0) {
		if (st->ncell >= CELL_CAP) {
			st->d->idents[ident].escaped = 1;
			return;
		}
		at = (int32_t)st->ncell++;
	}
	st->cells[at].root = root;
	st->cells[at].off = off;
	st->cells[at].ident = ident;
	st->cells[at].use_k = k;
	st->cells[at].birth = k;
	st->cells[at].dead = 0;
}

static void exit_death (FnState *st, int32_t id, uint32_t reg, int cell, int64_t off, uint32_t use_k, uint8_t owns)
{
	Death dth = {
		.ident = id, .reg = reg, .off = off, .use_k = use_k, .at = 0,
		.cell = (uint8_t)cell, .before = 0, .owns = owns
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
	st->d->idents[id].needs_free = 1;
	if (reg < st->nn) st->regs[reg].prov = id;
}

static void root_stack_ident (FnState *st, uint32_t root, uint32_t sym, uint32_t k)
{
	int32_t id = st->root_ids[root];

	if (sym == 0) sym = NO_SYMBOL;

	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		st->root_ids[root] = id;
	}
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->dropped = 0;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
	st->root_init[root] = id;
	touch_ident(st, id, k);
}

static void make_stack_ident (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->alias < 0 || r->alias_off != 0) return;
	uint32_t root = (uint32_t)r->alias;
	TypeId rt = st->fn->reg_types[root];

	if (type_kind(rt) != TK_CLASS) return;
	root_stack_ident(st, root, sym, k);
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
			"passing a stack array to '%.*s', which frees it",
			(int)callee->len, callee->name);
}

static void global_diag (FnState *st, int32_t id, uint32_t k)
{
	Ident *p = st->d->idents + id;
	IRInstr *in = st->ir->instrs + st->start + k;

	if (!st->record || p->warned || !in->line) return;
	if (!((p->foreign && p->needs_free)
			|| (p->pub && p->is_const && (p->needs_free || p->inited))))
		return;
	p->warned = 1;
	IRGlobal *g = st->ir->globals + p->root;

	error_report(st->d->sema->err, ERR_ERROR, (ErrorLoc){ in->line, 1, 1 },
			"cannot free global '%.*s': its lifetime is managed by the compiler",
			(int)g->len, g->name);
}

static void global_by (Ident *p, IRFn *callee)
{
	if (p->by || !callee) return;
	p->by = callee->name;
	p->by_len = callee->len;
}

static void release_value (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	Repr *r = st->regs + reg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	warn_stack_array(st, r, callee, k);
	if (id >= 0) {
		Ident *p = st->d->idents + id;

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

static void drop_value (FnState *st, uint32_t reg, uint32_t k, IRFn *callee)
{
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

static void apply_effect (FnState *st, uint32_t reg, uint8_t eff, uint32_t sym, uint32_t k, IRFn *callee)
{
	if (!(reg < st->nn)) return;
	switch (eff)
	{
	case IR_EFFECT_FREED:
		release_value(st, reg, callee, k);
		break;
	case IR_EFFECT_DROPPED:
		drop_value(st, reg, k, callee);
		break;
	case IR_EFFECT_REINIT: reinit_value(st, reg, sym, k); break;
	case IR_EFFECT_NONE: break;
	default: escape_repr(st, st->regs + reg, st->root_init); break;
	}
}

static void warn_dead_use (FnState *st, int32_t id, uint32_t k, Ident *p)
{
	IRInstr *in = st->ir->instrs + st->start + k;
	uint16_t len = 0;
	const char *name = in->line ? ident_name(st, id, &len) : NULL;

	if (!name || !st->record) return;
	p->warned = 1;
	const char *by = p->by ? p->by : "?";
	uint16_t by_len = p->by ? p->by_len : 1;

	if (p->released)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, 1, 1 },
				"'%.*s' was freed by '%.*s'; use after freeing",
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
	if (r->prov >= 0) touch_ident(st, r->prov, k);
	if (r->derived >= 0) touch_ident(st, r->derived, k);
	if (r->gref >= 0) touch_ident(st, r->gref, k);
	if (r->alias >= 0) touch_root(st, (uint32_t)r->alias, k);
	st->use_k[reg] = k;
}

static void copy_repr (FnState *st, uint32_t dst, uint32_t src, uint32_t k)
{
	kill_reg(st, dst, k);
	if (!(dst < st->nn) || !(src < st->nn)) return;
	Repr *d = st->regs + dst;

	*d = st->regs[src];
	d->is_const = 0;
	d->const_val = 0;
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

		g->needs_free |= p->needs_free;
		g->inited |= p->inited;
		if (p->destroy_sym != NO_SYMBOL) g->destroy_sym = p->destroy_sym;
		p->escaped = 1;
		return;
	}
	if (r->gref >= 0) d->idents[r->gref].escaped = 1;
}

static void handle_store_global (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t gid = global_ident(st, in->target, k);

	touch_reg(st, in->src1, k);
	if (gid < 0 || !st->record) return;
	IRGlobal *gl = st->ir->globals + in->target;
	Ident *p = st->d->idents + gid;
	int adopt = !p->stored && !gl->is_extern && !(gl->is_pub && !gl->is_const);
	Repr *v = in->src1 < st->nn ? st->regs + in->src1 : NULL;
	int32_t vid = v && v->prov >= 0 ? v->prov : (v ? v->derived : -1);
	int owned = (v && v->gref >= 0) || (vid >= 0
			&& (st->d->idents[vid].needs_free || st->d->idents[vid].inited));

	if (adopt) take_global_owner(st->d, gid, v);
	else if (owned) escape_repr(st, v, st->root_init);
	p->stored = 1;
	if (!adopt && (owned || p->needs_free || p->inited)) p->escaped = 1;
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

	kill_reg(st, in->dst, k);
	Repr *d = st->regs + in->dst;

	if (alias != -1 && in->src2 < st->nn && st->regs[in->src2].is_const) {
		int64_t delta = st->regs[in->src2].const_val;

		d->alias = alias;
		d->alias_off = in->op == IR_ADD ? off + delta : off - delta;
		return;
	}
	if (prov >= 0) d->derived = prov;
	else if (alias >= 0) escape_root(st, (uint32_t)alias);
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
}

static void handle_load (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	kill_reg(st, in->dst, k);
	int64_t off = in->imm64;
	int32_t root = -1;

	if (in->op == IR_LD_LOCAL && in->src1 < st->nn) {
		root = (int32_t)in->src1;
	} else if (in->src1 < st->nn && st->regs[in->src1].alias != -1
			&& st->regs[in->src1].alias != ALIAS_SRET) {
		root = st->regs[in->src1].alias;
		off += st->regs[in->src1].alias_off;
	} else if (in->src1 < st->nn && is_cell_root(st, in->src1)) {
		root = (int32_t)in->src1;
	}
	if (root < 0) return;
	touch_root(st, (uint32_t)root, k);
	int32_t at = find_cell(st, (uint32_t)root, off);

	if (at >= 0 && in->dst < st->nn) {
		st->cells[at].use_k = k;
		st->regs[in->dst].prov = (int32_t)st->cells[at].ident;
		touch_ident(st, (int32_t)st->cells[at].ident, k);
	} else if (at < 0 && st->root_init[root] >= 0 && in->dst < st->nn
			&& type_kind(st->fn->reg_types[root]) == TK_CLASS) {
		TypeId t = st->fn->reg_types[in->dst];

		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
		if (type_kind(t) == TK_PTR || type_is_aggregate(t))
			st->d->idents[st->root_init[root]].escaped = 1;
	}
}

static void handle_store_ident (FnState *st, int32_t root, int64_t off, uint32_t k, int32_t id)
{
	if (root >= 0 && off == 0 && is_cell_root(st, (uint32_t)root)) {
		kill_cell(st, (uint32_t)root, off, k);
		put_cell(st, (uint32_t)root, off, (uint32_t)id, k);
		touch_ident(st, id, k);
		return;
	}
	if (st->summary && root == ALIAS_SRET) return;
	st->d->idents[id].escaped = 1;
}

static void handle_store_copy (FnState *st, IRInstr *in, int32_t root)
{
	if (root < 0 || !(in->src2 < st->nn)) return;
	int32_t srcroot = st->regs[in->src2].load_root;

	if (srcroot < 0 || srcroot == root) return;
	if (type_kind(st->fn->reg_types[root]) != TK_CLASS) return;
	if (type_kind(st->fn->reg_types[srcroot]) != TK_CLASS) return;
	if (st->fn->reg_types[root] != st->fn->reg_types[srcroot]) return;
	if (st->root_init[srcroot] >= 0) st->d->idents[st->root_init[srcroot]].escaped = 1;
}

static void ret_track (FnState *st, uint32_t i, int32_t id)
{
	if (i >= st->ret_n) return;
	if (st->ret_ids[i] == RET_UNSET) st->ret_ids[i] = id;
	else if (st->ret_ids[i] != id) st->ret_ids[i] = RET_CONFLICT;
}

static void handle_store (FnState *st, IRInstr *in, uint32_t k)
{
	int64_t off = in->imm64;
	int32_t root = -1;

	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	if (in->op == IR_STR_LOCAL && in->src1 < st->nn) {
		root = (int32_t)in->src1;
	} else if (in->src1 < st->nn && st->regs[in->src1].alias != -1) {
		root = st->regs[in->src1].alias;
		off += st->regs[in->src1].alias_off;
	} else if (in->src1 < st->nn && is_cell_root(st, in->src1)) {
		root = (int32_t)in->src1;
	}
	if (root >= 0) touch_root(st, (uint32_t)root, k);
	if (in->src2 < st->nn && st->regs[in->src2].class_ret >= 0 && off == 0
			&& root >= 0 && type_kind(st->fn->reg_types[root]) == TK_CLASS) {
		root_stack_ident(st, (uint32_t)root,
				(uint32_t)st->regs[in->src2].class_ret, k);
		return;
	}
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
	if (root == ALIAS_SRET && in->src2 < st->nn && st->summary) {
		int32_t rid = value_ident(st, in->src2);

			for (uint32_t i = 0; rid >= 0 && i < st->ret_n; i++)
			if ((int64_t)st->ret_offs[i] == off) ret_track(st, i, rid);
	} else if (root == ALIAS_SRET && in->src2 < st->nn
			&& st->regs[in->src2].load_root >= 0
			&& st->root_init[st->regs[in->src2].load_root] >= 0) {
		st->d->idents[st->root_init[st->regs[in->src2].load_root]].escaped = 1;
	}
	int32_t id = value_ident(st, in->src2);

	if (id >= 0) {
		handle_store_ident(st, root, off, k, id);
		return;
	}
	if (root >= 0) kill_cell(st, (uint32_t)root, off, k);
	handle_store_copy(st, in, root);
}

static void handle_misc (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	if (in->op == IR_SELECT) touch_reg(st, in->cond, k);
	kill_reg(st, in->dst, k);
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

static void handle_ret (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	if (st->summary) {
		int32_t id = in->src1 < st->nn && st->regs[in->src1].prov >= 0
				? st->regs[in->src1].prov : RET_NONE;

		if (in->src1 != NO_REG) ret_track(st, 0, id);
		return;
	}
	if (in->src1 < st->nn) escape_repr(st, st->regs + in->src1, st->root_init);
	if (in->src2 < st->nn) escape_repr(st, st->regs + in->src2, st->root_init);
	escape_return_load(st, in->src1);
	escape_return_load(st, in->src2);
}

static void handle_param (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (in->dst >= st->nn) return;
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

static void ret_heap (FnState *st, uint32_t dst, uint32_t k, uint32_t sym, int init)
{
	make_heap_ident(st, dst, k);
	if (!(dst < st->nn) || st->regs[dst].prov < 0) return;
	Ident *p = st->d->idents + st->regs[dst].prov;

	p->needs_free = 1;
	if (!init) return;
	p->inited = 1;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
}

static void ret_cell (FnState *st, uint32_t root, uint32_t off, uint32_t k, uint32_t i, uint32_t sym, int init)
{
	int32_t id = st->cell_ids[k * RET_MAX + i];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		st->cell_ids[k * RET_MAX + i] = id;
	}
	Ident *p = st->d->idents + id;

	p->needs_free = 1;
	if (init) {
		p->inited = 1;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
	}
	put_cell(st, root, off, (uint32_t)id, k);
}

static void apply_one_ret (FnState *st, IRFn *fn, uint32_t ret, uint32_t i, IRInstr *in, uint32_t sret_reg, uint32_t k)
{
	uint8_t eff = fn->ret_count > 1 ? fn->ret_effects[i] : fn->ret_effect;

	if (eff == IR_RET_NONE) return;
	TypeId t = fn_ret_type_at(st->ir, fn, i);
	uint32_t sym = class_sym_of(st->d, t);
	int init = eff == IR_RET_DELETE || eff == IR_RET_DROP;

	if (fn_ret_count(st->ir, fn) == 1 && !fn_uses_sret(st->ir, ret)) {
		if (in->dst >= st->nn) return;
		if (eff == IR_RET_DROP) {
			st->regs[in->dst].class_ret = (int32_t)sym;
			st->last_ret_class = (int32_t)sym;
		} else {
			ret_heap(st, in->dst, k, sym, init);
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
	if (i < RET_MAX) ret_cell(st, root, ret_off(st->ir, ret, i), k, i, sym, init);
}

static void apply_ret (FnState *st, IRFn *fn, IRInstr *in, uint32_t k, uint32_t sret_reg)
{
	uint32_t ret = fn_ret_node(st->ir, fn);
	uint32_t n = fn_ret_count(st->ir, fn);

	st->last_ret_class = -1;
	if (ret == NO_NODE) {
		if (in->dst < st->nn && fn->ret_effect != IR_RET_NONE)
			ret_heap(st, in->dst, k, NO_SYMBOL, fn->ret_effect == IR_RET_DELETE);
		return;
	}
	if (!n) return;
	if (n > 1 && !fn->ret_effects) return;
	for (uint32_t i = 0; i < n && i < RET_MAX; i++)
		apply_one_ret(st, fn, ret, i, in, sret_reg, k);
}

static void apply_call (FnState *st, IRInstr *in, uint32_t k)
{
	int ind = in->op == IR_CALL_IND;
	IRFn *fn = ind ? NULL : st->ir->fns + in->target;
	uint32_t sret_reg = NO_REG;
	uint32_t rnode = fn ? fn_ret_node(st->ir, fn) : NO_NODE;
	int sret = rnode != NO_NODE && fn_uses_sret(st->ir, rnode);

	if (ind) touch_reg(st, in->src1, k);
	st->in_args = 1;
	for (uint32_t i = 0; i < st->arg_n; i++) {
		Pending p = st->args[i];
		uint8_t eff = IR_EFFECT_ESCAPE;

		touch_reg(st, p.val, k);
		if (fn && fn->has_effects && fn->param_effects && p.slot < fn->effect_count)
			eff = fn->param_effects[p.slot];
		else if (fn && fn->has_effects && fn->has_vararg_effect)
			eff = fn->vararg_effect;
		apply_effect(st, p.val, eff, fn ? fn->destroy_sym : NO_SYMBOL, k, fn);
		if (sret && p.slot == 0) sret_reg = p.val;
	}
	st->in_args = 0;
	st->arg_n = 0;
	kill_reg(st, in->dst, k);
	if (ind || !fn || !fn->has_effects) return;
	apply_ret(st, fn, in, k, sret_reg);
}

static void analyze_instr (FnState *st, uint32_t k)
{
	IRInstr *in = st->ir->instrs + st->start + k;

	switch (in->op)
	{
	case IR_MOVE: case IR_EXTEND: case IR_CVT:
		touch_reg(st, in->src1, k);
		copy_repr(st, in->dst, in->src1, k);
		return;
	case IR_CONST: handle_const(st, in, k); return;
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

static void exit_ident (FnState *st, uint32_t b, int32_t id, int force)
{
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

	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (c->use_k > use) use = c->use_k;
		if (reg == NO_REG && c->use_k >= best) {
			best = c->use_k;
			reg = c->root;
			off = c->off;
			cell = 1;
		}
	}
	mark_dead(st, id);
	if (reg != NO_REG) exit_death(st, id, reg, cell, off, use, 1);
	else st->d->idents[id].escaped = 1;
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
		exit_ident(st, b, rp->prov, 0);
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || ident_cell_alive(st, b, (int32_t)c->ident)) continue;
		exit_ident(st, b, (int32_t)c->ident, 1);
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

static void clear_dead_roots (FnState *st, uint32_t b)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (st->root_init[r] < 0 || root_alias_live(st, r)) continue;
		uint32_t init = st->block_of[st->d->idents[st->root_init[r]].birth];

		if (reg_live_out(st, b, r) && reach_use(st, b, init, r)) continue;
		exit_death(st, st->root_init[r], r, 0, 0, st->use_k[r], 1);
		st->root_init[r] = -1;
	}
}

static void block_exit (FnState *st, uint32_t b)
{
	exit_deaths(st, b);
	for (uint32_t r = 0; r < st->nn; r++)
		if (!reg_live_out(st, b, r)) repr_clear(st->regs + r);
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

/* The value is live out of some predecessor but not live in here: it dies on
 * entry to this block, so the call goes right after the block's label. */
static void entry_ident (FnState *st, uint32_t b, int32_t id)
{
	if (holder_live_in(st, b, id)) return;
	uint32_t reg = NO_REG;
	uint32_t best = 0;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || rp->prov != id) continue;
		if (reg == NO_REG || st->use_k[r] >= best) {
			best = st->use_k[r];
			reg = r;
		}
	}
	int64_t off = 0;
	uint8_t cell = 0;

	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (reg == NO_REG && c->use_k >= best) {
			best = c->use_k;
			reg = c->root;
			off = c->off;
			cell = 1;
		}
	}
	mark_dead(st, id);
	if (!st->record) return;
	if (reg == NO_REG) {
		st->d->idents[id].escaped = 1;
		return;
	}
	uint32_t bstart = st->cfg.blocks[b].start - st->start;

	add_row(st, id, reg, cell, off, bstart, st->ir->instrs[st->start + bstart].op == IR_LABEL ? 0 : 1);
}

static void entry_deaths (FnState *st, uint32_t b)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || rp->prov < 0 || (li[r >> 6] & (1ull << (r & 63)))) continue;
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
		if (st->root_init[r] >= 0) st->d->idents[st->root_init[r]].escaped = 1;
		if (other[r] >= 0) st->d->idents[other[r]].escaped = 1;
		st->root_init[r] = -1;
	}
}

static void merge_cells (FnState *st, uint32_t b, Cell *other, uint32_t other_n)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t i = st->ncell; i-- > 0;) {
		Cell *c = st->cells + i;
		uint32_t j = 0;

		while (j < other_n && (other[j].root != c->root || other[j].off != c->off
				|| other[j].ident != c->ident || other[j].birth != c->birth
				|| other[j].dead != c->dead)) j++;
		if (!c->dead && (li[c->root >> 6] & (1ull << (c->root & 63)))
				&& j == other_n)
			st->d->idents[c->ident].escaped = 1;
		if (c->dead || !(li[c->root >> 6] & (1ull << (c->root & 63)))
				|| j == other_n) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	}
	for (uint32_t i = 0; i < other_n; i++) {
		Cell *c = other + i;
		uint32_t j = 0;

		while (j < st->ncell && (st->cells[j].root != c->root
				|| st->cells[j].off != c->off || st->cells[j].ident != c->ident
				|| st->cells[j].birth != c->birth || st->cells[j].dead != c->dead)) j++;
		if (!c->dead && (li[c->root >> 6] & (1ull << (c->root & 63)))
				&& j == st->ncell)
			st->d->idents[c->ident].escaped = 1;
	}
}

static void merge_pred (FnState *st, uint32_t b, uint32_t p)
{
	BlockState *ps = st->bs + p;
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *a = st->regs + r;
		Repr *x = ps->out + r;

		if (!(li[r >> 6] & (1ull << (r & 63))) || repr_eq(a, x)) continue;
		escape_repr(st, a, st->root_init);
		escape_repr(st, x, ps->out_root);
		repr_clear(a);
		st->use_k[r] = 0;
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
		if (!(li[r >> 6] & (1ull << (r & 63))))
			repr_clear(st->regs + r);
}

static int state_diff (FnState *st, Repr *regs, uint32_t *use, int32_t *roots, Cell *cells, uint32_t ncell)
{
	int diff = ncell != st->ncell;

	diff |= memcmp(use, st->use_k, sizeof(uint32_t) * st->nn) != 0;
	for (uint32_t r = 0; r < st->nn && !diff; r++)
		diff = !repr_eq(regs + r, st->regs + r) || roots[r] != st->root_init[r];
	for (uint32_t i = 0; i < ncell && i < st->ncell && !diff; i++)
		diff = cells[i].root != st->cells[i].root || cells[i].off != st->cells[i].off
				|| cells[i].ident != st->cells[i].ident
				|| cells[i].use_k != st->cells[i].use_k
				|| cells[i].birth != st->cells[i].birth
				|| cells[i].dead != st->cells[i].dead;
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
	entry_deaths(st, b);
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
	st->heap_at = alloc_minus1(ir, st->count);
	st->block_of = alloc_bytes(ir, sizeof(uint32_t) * st->count);
	st->seen = alloc_bytes(ir, st->block_n);
	st->stk = arena_alloc(ir->arena, sizeof(uint32_t) * st->block_n);
	st->cells = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
	st->args = alloc_bytes(ir, sizeof(Pending) * st->count);
	st->cell_ids = alloc_minus1(ir, st->count * RET_MAX);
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
	for (uint32_t i = 0; i < d->ir->defer_count; i++)
		if (d->ir->defers[i].fn == f) return 0;
	return 1;
}

static void setup_params (FnState *st)
{
	st->param_n = st->fn->param_count;
	st->param_ids = alloc_minus1(st->ir, st->param_n);
	for (uint32_t k = 0; k < cfg_entry_len(st->ir, st->fn); k++) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->op != IR_PARAM || in->dst == st->fn->sret) continue;
		if (in->target >= st->param_n || type_kind(in->data_type) != TK_PTR)
			continue;
		st->param_ids[in->target] = new_ident(st, IDENT_PARAM, k, in->dst);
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
	st->ret_offs = alloc_bytes(st->ir, sizeof(uint32_t) * (n ? n : 1));
	for (uint32_t i = 0; i < n; i++)
		st->ret_offs[i] = ret_off(st->ir, ret, i);
}

static uint8_t ident_effect (const Ident *p)
{
	if (p->escaped) return IR_EFFECT_ESCAPE;
	if (p->released) return IR_EFFECT_FREED;
	if (p->dropped) return IR_EFFECT_DROPPED;
	if (p->inited) return IR_EFFECT_REINIT;
	return IR_EFFECT_NONE;
}

static uint8_t ret_effect_from (FnState *st, int32_t id)
{
	if (id < 0) return IR_RET_NONE;
	Ident *p = st->d->idents + id;

	if (p->kind != IDENT_HEAP || !p->needs_free) return IR_RET_NONE;
	if (p->inited && p->destroy_sym != NO_SYMBOL) return IR_RET_DELETE;
	return IR_RET_FREE;
}

static int write_ret_effects (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	for (uint32_t i = 0; i < st->ret_n; i++) {
		uint8_t eff = IR_RET_NONE;
		TypeId t = fn_ret_type_at(st->ir, fn, i);

		if (st->ret_n == 1 && type_kind(t) == TK_CLASS)
			eff = IR_RET_DROP;
		else if (st->ret_ids[i] >= 0)
			eff = ret_effect_from(st, st->ret_ids[i]);
		if (st->ret_n == 1) {
			if (fn->ret_effect != eff) {
				fn->ret_effect = eff;
				changed = 1;
			}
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
	}
	return changed;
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
	for (uint32_t slot = 0; slot < fn->effect_count; slot++) {
		uint8_t eff = IR_EFFECT_NONE;

		if (slot < st->param_n && st->param_ids[slot] >= 0)
			eff = ident_effect(st->d->idents + st->param_ids[slot]);
		if (fn->param_effects[slot] != eff) {
			fn->param_effects[slot] = eff;
			changed = 1;
		}
	}
	if (!fn->has_vararg_effect && fn->decl != NO_NODE
			&& fn->decl < st->ir->ast->count) {
		ASTNode *args = st->ir->ast->nodes + st->ir->ast->nodes[fn->decl].child;

		if (args->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
			fn->vararg_effect = IR_EFFECT_ESCAPE;
			fn->has_vararg_effect = 1;
		}
	}
	return write_ret_effects(st) | changed;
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
	setup_cfg(&st);
	if (!alloc_states(&st)) return 0;
	build_preds(&st);
	for (uint32_t b = 0; b < st.block_n; b++) {
		uint32_t lo = st.cfg.blocks[b].start - st.start;
		uint32_t hi = lo + st.cfg.blocks[b].count;

		for (uint32_t k = lo; k < hi; k++) st.block_of[k] = b;
	}
	set_ret_class(&st);
	if (summary) {
		setup_params(&st);
		setup_ret(&st);
	}
	solve_fn(&st);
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
	return 0;
}

void alloc_ident_table (Destroyer *d)
{
	if (d->idents) return;
	d->ident_cap = d->ir->instr_count + 2 * d->ir->reg_count + 16;
	d->idents = arena_alloc(d->ir->arena, sizeof(Ident) * d->ident_cap);
	d->insert_cap = (d->ir->instr_count + d->ir->reg_count) * 2 + 16;
	d->inserts = arena_alloc(d->ir->arena, sizeof(Insertion) * d->insert_cap);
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
}

static void schedule_private (Destroyer *d, int32_t id)
{
	Ident *p = d->idents + id;
	IRFn *fn = d->ir->fns + p->last_fn;

	if (p->multi || !fn_runs_once(d->ir, p->last_fn)) return;
	if (!ident_free(p) && !ident_destroy(p)) return;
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
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ n->line, n->col, n->len },
				"public global '%.*s' is not const; it is not destroyed at module exit",
				(int)n->len, n->str);
	}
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
}

static void finalize_globals (Destroyer *d)
{
	for (uint32_t g = 0; g < d->global_count; g++) {
		int32_t id = d->global_ids[g];
		IRGlobal *gl = d->ir->globals + g;

		if (id < 0) continue;
		Ident *p = d->idents + id;

		if (gl->is_extern || p->escaped || p->released || p->dropped) continue;
		if (!gl->is_pub) {
			schedule_private(d, id);
			continue;
		}
		if (!gl->is_const) continue;
		if (!ident_free(p) && !ident_destroy(p)) continue;
		gl->owns_heap = p->needs_free;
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
	ir->instr_count = ir->fns[ir->destroy_fn].start;
	ir->fn_count--;
	ir->destroy_fn = NO_REG;
	ir->destroy_globs_point = 0;
}

void analyze_all (Destroyer *d)
{
	alloc_ident_table(d);
	d->ident_count = 0;
	d->insert_count = 0;
	d->global_count = d->ir->global_count;
	d->global_ids = alloc_minus1(d->ir, d->global_count);
	for (uint32_t f = 0; f < d->ir->fn_count; f++)
		if (fn_eligible(d, f)) analyze_body(d, f, 0);
	finalize_globals(d);
	warn_public_globals(d);
	if (d->insert_count)
		qsort(d->inserts, d->insert_count, sizeof(Insertion), insert_cmp);
	drop_empty_destroy(d);
}
