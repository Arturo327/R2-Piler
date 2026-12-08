#include "destroy/destroy.h"
#include "ir/cfg.h"
#include "ir/internal.h"

#include <stdlib.h>
#include <string.h>

#define ALIAS_SRET (-2)
#define CELL_CAP 64u
#define STATE_CAP (64ull << 20)

/* Provenance of one virtual register. Registers are not SSA, so this is a
 * flow state: it is merged over predecessors and cleared on redefinition. */
typedef struct Repr {
	int32_t prov;
	int32_t derived;
	int32_t alias;
	int32_t load_root;
	int64_t alias_off;
	int64_t load_off;
	int64_t const_val;
	uint8_t is_const;
	uint8_t dead;
} Repr;

/* Handle stored in a local descriptor: (root, off) holds `ident`. */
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
	if (a->dead != b->dead) return 0;
	return !a->is_const || a->const_val == b->const_val;
}

static void init_state (FnState *st, Repr *regs, uint32_t *use, int32_t *roots)
{
	for (uint32_t i = 0; i < st->nn; i++) repr_clear(regs + i);
	memset(use, 0, sizeof(uint32_t) * st->nn);
	memset(roots, 0xFF, sizeof(int32_t) * st->nn);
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
	return id;
}

static void touch_ident (FnState *st, int32_t id, uint32_t k)
{
	if (id < 0) return;
	Ident *p = st->d->idents + id;

	if (k > p->last_use) p->last_use = k;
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

static int is_cell_root (FnState *st, uint32_t root)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_SLICE) return 1;
	return type_kind(t) == TK_ARRAY && types[t].base == TYPE_u64;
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

	if (d->insert_count >= d->insert_cap) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = point;
	ins->ident = (uint32_t)id;
	ins->reg = reg;
	ins->birth = d->idents[id].birth;
	ins->off = off;
	ins->before = before;
	ins->cell = cell;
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

static void make_stack_ident (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->alias < 0 || r->alias_off != 0) return;
	uint32_t root = (uint32_t)r->alias;
	TypeId rt = st->fn->reg_types[root];

	if (type_kind(rt) != TK_CLASS) return;
	int32_t id = st->root_ids[root];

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

static void mark_dead (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id) st->regs[r].dead = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((int32_t)st->cells[i].ident == id) st->cells[i].dead = 1;
}

static void mark_live (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id) st->regs[r].dead = 0;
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

static void release_value (FnState *st, uint32_t reg)
{
	Repr *r = st->regs + reg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (id >= 0) {
		st->d->idents[id].released = 1;
		mark_dead(st, id);
		return;
	}
	if (r->alias >= 0 && st->root_init[r->alias] >= 0)
		st->d->idents[st->root_init[r->alias]].released = 1;
}

static void drop_value (FnState *st, uint32_t reg, uint32_t k)
{
	Repr *r = st->regs + reg;
	int32_t id = value_ident(st, reg);

	if (id < 0) {
		if (r->alias >= 0 && st->root_init[r->alias] >= 0)
			st->d->idents[st->root_init[r->alias]].dropped = 1;
		return;
	}
	st->d->idents[id].dropped = 1;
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

	if (id >= 0) {
		Ident *p = st->d->idents + id;

		p->inited = 1;
		p->dropped = 0;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
		mark_live(st, id);
		purge_inserts(st, id);
		return;
	}
	if (r->alias >= 0 && st->root_init[r->alias] >= 0) mark_live(st, st->root_init[r->alias]);
	make_stack_ident(st, reg, sym, k);
}

static void apply_effect (FnState *st, uint32_t reg, uint8_t eff, uint32_t sym, uint32_t k)
{
	if (!(reg < st->nn)) return;
	switch (eff)
	{
	case IR_EFFECT_FREED: release_value(st, reg); break;
	case IR_EFFECT_DROPPED: drop_value(st, reg, k); break;
	case IR_EFFECT_REINIT: reinit_value(st, reg, sym, k); break;
	case IR_EFFECT_NONE: break;
	default: escape_repr(st, st->regs + reg, st->root_init); break;
	}
}

static void touch_reg (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->prov >= 0) touch_ident(st, r->prov, k);
	if (r->derived >= 0) touch_ident(st, r->derived, k);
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
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
	if (root == ALIAS_SRET && in->src2 < st->nn
			&& st->regs[in->src2].load_root >= 0
			&& st->root_init[st->regs[in->src2].load_root] >= 0)
		st->d->idents[st->root_init[st->regs[in->src2].load_root]].escaped = 1;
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
	if (in->src1 < st->nn) escape_repr(st, st->regs + in->src1, st->root_init);
	if (in->src2 < st->nn) escape_repr(st, st->regs + in->src2, st->root_init);
	escape_return_load(st, in->src1);
	escape_return_load(st, in->src2);
}

static void handle_arg (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	if (st->arg_n >= st->count) return;
	st->args[st->arg_n++] = (Pending){ in->target, in->src1 };
}

static void apply_call (FnState *st, IRInstr *in, uint32_t k)
{
	int ind = in->op == IR_CALL_IND;
	IRFn *fn = ind ? NULL : st->ir->fns + in->target;

	if (ind) touch_reg(st, in->src1, k);
	for (uint32_t i = 0; i < st->arg_n; i++) {
		Pending p = st->args[i];
		uint8_t eff = IR_EFFECT_ESCAPE;

		touch_reg(st, p.val, k);
		if (fn && fn->has_effects && fn->param_effects && p.slot < fn->effect_count)
			eff = fn->param_effects[p.slot];
		apply_effect(st, p.val, eff, fn ? fn->destroy_sym : NO_SYMBOL, k);
	}
	st->arg_n = 0;
	kill_reg(st, in->dst, k);
	if (!ind && fn->has_effects && fn->ret_effect == IR_RET_FREE && in->dst < st->nn)
		make_heap_ident(st, in->dst, k);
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
	case IR_LD_PTR: case IR_LD_LOCAL: handle_load(st, in, k); return;
	case IR_STR_PTR: case IR_STR_LOCAL: handle_store(st, in, k); return;
	case IR_STR_GLOBAL:
		touch_reg(st, in->src1, k);
		if (in->src1 < st->nn) escape_repr(st, st->regs + in->src1, st->root_init);
		return;
	case IR_ADD: case IR_SUB: handle_add_sub(st, in, k); return;
	case IR_ARG: handle_arg(st, in, k); return;
	case IR_CALL: case IR_CALL_IND: apply_call(st, in, k); return;
	case IR_RET: case IR_RETHI: handle_ret(st, in, k); return;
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

/* Values recreated inside a loop keep their slot register live across the
 * back edge, so plain liveness would never end their lifetime. They die at
 * the end of the iteration when every later use needs a fresh initialization
 * first: no use is reachable from here without entering the defining block. */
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

	if (fn->is_extern || fn->is_destroy || f == d->ir->init_fn || fn->count < 2)
		return 0;
	if (fn->reg_count == 0) return 0;
	for (uint32_t i = 0; i < d->ir->defer_count; i++)
		if (d->ir->defers[i].fn == f) return 0;
	return 1;
}

static void analyze_fn (Destroyer *d, uint32_t f)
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
	if (!alloc_states(&st)) return;
	build_preds(&st);
	for (uint32_t b = 0; b < st.block_n; b++) {
		uint32_t lo = st.cfg.blocks[b].start - st.start;
		uint32_t hi = lo + st.cfg.blocks[b].count;

		for (uint32_t k = lo; k < hi; k++) st.block_of[k] = b;
	}
	set_ret_class(&st);
	solve_fn(&st);
	record_fn(&st);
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

void analyze_all (Destroyer *d)
{
	d->ident_cap = d->ir->instr_count + d->ir->reg_count + 1;
	d->idents = arena_alloc(d->ir->arena, sizeof(Ident) * d->ident_cap);
	d->ident_count = 0;
	d->insert_cap = (d->ir->instr_count + d->ir->reg_count) * 2 + 16;
	d->inserts = arena_alloc(d->ir->arena, sizeof(Insertion) * d->insert_cap);
	d->insert_count = 0;
	for (uint32_t f = 0; f < d->ir->fn_count; f++)
		if (fn_eligible(d, f)) analyze_fn(d, f);
	if (d->insert_count)
		qsort(d->inserts, d->insert_count, sizeof(Insertion), insert_cmp);
}