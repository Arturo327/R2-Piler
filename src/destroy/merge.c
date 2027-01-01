#include "destroy/analysis.h"

static int same_slot_stack (FnState *st, uint32_t r, int32_t a, int32_t b)
{
	if (a < 0 || b < 0 || a == b) return 0;
	Ident *x = st->d->idents + a;
	Ident *y = st->d->idents + b;

	if (x->kind == IDENT_STACK && y->kind == IDENT_STACK)
		return x->root == r && y->root == r
				&& x->destroy_sym == y->destroy_sym && x->destroy_sym != NO_SYMBOL;
	if (x->kind == IDENT_HEAP && y->kind == IDENT_HEAP)
		return x->root == r && y->root == r
				&& x->destroy_sym == y->destroy_sym
				&& release_same(x->release_sym, y->release_sym);
	return 0;
}

static int heap_same_owner (const Ident *x, const Ident *y)
{
	return x != y && x->kind == IDENT_HEAP && y->kind == IDENT_HEAP
			&& x->destroy_sym == y->destroy_sym
			&& release_same(x->release_sym, y->release_sym);
}

static void drop_heap_root (Ident *y)
{
	y->escaped = 1;
	y->unproven = 1;
	y->dropped = 1;
}

static int heap_join_dynamic_t (FnState *st, TypeId t, int32_t pid, int32_t xid)
{
	if (pid < 0 || xid < 0 || pid == xid) return 0;
	Ident *x = st->d->idents + pid;
	Ident *y = st->d->idents + xid;

	if (x->kind != IDENT_HEAP || y->kind != IDENT_HEAP) return 0;
	if (!x->inited || !y->inited) return 0;
	if (x->destroy_sym == NO_SYMBOL || y->destroy_sym == NO_SYMBOL)
		return 0;
	if (!release_same(x->release_sym, y->release_sym)) return 0;
	t = type_repr(t);
	if (type_kind(t) != TK_PTR) return 0;
	TypeId cls = type_canon(type_unconst_of(types[t].base));

	if (type_kind(cls) != TK_CLASS) return 0;
	if (types[cls].has_vtable && types[cls].vtable_count) return 1;
	return class_destroy_sym(st->d, cls) != NO_SYMBOL;
}

static void heap_keep_dynamic_t (FnState *st, TypeId t, int32_t keep, int32_t drop)
{
	Ident *k = st->d->idents + keep;
	Ident *o = st->d->idents + drop;

	t = type_repr(t);
	TypeId cls = type_kind(t) == TK_PTR
			? type_canon(type_unconst_of(types[t].base)) : TYPE_ERROR;

	drop_heap_root(o);
	o->unproven = 0;
	o->returned = 1;
	k->escaped = 0;
	k->dropped = 0;
	k->released = 0;
	k->unproven = 0;
	if (cls != TYPE_ERROR && types[cls].has_vtable
			&& types[cls].vtable_count)
		k->concrete = 0;
	else {
		uint32_t dsym = cls != TYPE_ERROR
				? class_destroy_sym(st->d, cls) : NO_SYMBOL;

		if (dsym != NO_SYMBOL) k->destroy_sym = dsym;
		k->concrete = 1;
	}
}

static int heap_merge_pair (FnState *st, TypeId t, int32_t pid, int32_t xid)
{
	if (pid < 0 || xid < 0) return -1;
	int keep = pid < xid ? pid : xid;
	int drop = pid < xid ? xid : pid;

	if (heap_same_owner(st->d->idents + pid, st->d->idents + xid)) {
		drop_heap_root(st->d->idents + drop);
		st->d->idents[drop].unproven = 0;
		return keep;
	}
	if (!heap_join_dynamic_t(st, t, pid, xid)) return -1;
	heap_keep_dynamic_t(st, t, keep, drop);
	return keep;
}

static void merge_roots_dead_mark (FnState *st, uint32_t r, int32_t other_r)
{
	int32_t cur = st->root_init[r];

	if (cur >= 0 && st->d->idents[cur].alias_of >= 0
			&& st->d->idents[cur].escaped)
		st->d->idents[cur].dropped = 1;
	if (other_r >= 0 && other_r != cur
			&& st->d->idents[other_r].alias_of >= 0
			&& st->d->idents[other_r].escaped)
		st->d->idents[other_r].dropped = 1;
}

int root_live_merge (FnState *st, uint32_t b, uint32_t root)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	if (li[root >> 6] & (1ull << (root & 63))) return 1;
	for (uint32_t q = 0; q < st->nn; q++) {
		if (!(li[q >> 6] & (1ull << (q & 63)))) continue;
		Repr *rp = st->regs + q;

		if (rp->dead) continue;
		if (rp->alias == (int32_t)root) return 1;
		if (rp->load_root == (int32_t)root
				&& (rp->prov >= 0 || rp->derived >= 0
					|| type_is_aggregate(st->fn->reg_types[q])
					|| type_kind(st->fn->reg_types[q]) == TK_PTR))
			return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root && !st->cells[i].dead) return 1;
	return 0;
}

static void merge_roots (FnState *st, uint32_t b, int32_t *other)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (!root_live_merge(st, b, r)) {
			merge_roots_dead_mark(st, r, other[r]);
			st->root_init[r] = -1;
			continue;
		}
		int32_t cur = st->root_init[r];
		if (cur == other[r]) continue;
		if (cur < 0 || other[r] < 0) {
			int32_t keep = cur >= 0 ? cur : other[r];

			st->d->idents[keep].may_null = 1;
			st->root_init[r] = keep;
			continue;
		}
		if (same_slot_stack(st, r, cur, other[r])) {
			st->d->idents[other[r]].escaped = 0;
			continue;
		}
		int keep = heap_merge_pair(st, st->fn->reg_types[r], cur, other[r]);

		if (keep >= 0) {
			st->root_init[r] = keep;
			continue;
		}
		st->d->idents[cur].escaped = 1;
		st->d->idents[cur].unproven = 1;
		st->d->idents[other[r]].escaped = 1;
		st->d->idents[other[r]].unproven = 1;
		st->root_init[r] = -1;
	}
}

static void cell_escape_mark (FnState *st, const Cell *c)
{
	st->d->idents[c->ident].escaped = 1;
	st->d->idents[c->ident].unproven = 1;
}

static TypeId cell_value_type (FnState *st, const Cell *c)
{
	if (c->root >= st->nn) return TYPE_ERROR;
	TypeId rt = type_repr(st->fn->reg_types[c->root]);

	if (c->space == 1) {
		if (type_kind(rt) != TK_PTR) return TYPE_ERROR;
		return type_repr(types[rt].base);
	}
	if (c->space == 2) {
		if (type_kind(rt) != TK_SLICE && type_kind(rt) != TK_ARRAY)
			return TYPE_ERROR;
		return type_repr(type_flat_element(rt));
	}
	if (type_kind(rt) == TK_STRUCT || type_kind(rt) == TK_CLASS) {
		TypeId ft = field_type_at(st, c->root, c->off);

		return ft == TYPE_ERROR ? TYPE_ERROR : type_repr(ft);
	}
	if (type_kind(rt) == TK_ARRAY || type_kind(rt) == TK_SLICE)
		return type_repr(type_flat_element(rt));
	return TYPE_ERROR;
}

static int cell_slot_match (const Cell *a, const Cell *b)
{
	return a->root == b->root && a->off == b->off
			&& a->space == b->space && a->dead == b->dead;
}

static int cell_merge_ident (FnState *st, Cell *c, const Cell *o)
{
	if (c->ident == o->ident) return 1;
	Ident *x = st->d->idents + c->ident;
	Ident *y = st->d->idents + o->ident;

	if (x->kind == IDENT_HEAP && y->kind == IDENT_HEAP) {
		TypeId t = cell_value_type(st, c);
		int keep = heap_merge_pair(st, t, (int)c->ident, (int)o->ident);

		if (keep >= 0) {
			c->ident = (uint32_t)keep;
			return 1;
		}
	}
	cell_escape_mark(st, c);
	cell_escape_mark(st, o);
	return 0;
}

static void merge_cells (FnState *st, uint32_t b, Cell *other, uint32_t other_n)
{
	uint64_t *li = st->cfg.blocks[b].live_in;
	uint8_t used[CELL_CAP];

	memset(used, 0, other_n);
	for (uint32_t i = st->ncell; i-- > 0;) {
		Cell *c = st->cells + i;
		int live = (li[c->root >> 6] & (1ull << (c->root & 63))) != 0;
		int32_t found = -1;

		if (!c->dead && live)
			for (uint32_t j = 0; j < other_n; j++)
				if (!used[j] && cell_slot_match(c, other + j)) {
					found = (int32_t)j;
					break;
				}
		if (!c->dead && live && found >= 0) {
			used[found] = 1;
			Cell *o = other + found;

			if (cell_merge_ident(st, c, o)) {
				if (o->use_k > c->use_k) c->use_k = o->use_k;
				if (o->birth < c->birth) c->birth = o->birth;
				continue;
			}
		} else if (!c->dead && live) cell_escape_mark(st, c);
		st->ncell--;
		st->cells[i] = st->cells[st->ncell];
	}
	for (uint32_t i = 0; i < other_n; i++) {
		Cell *c = other + i;
		int live = (li[c->root >> 6] & (1ull << (c->root & 63))) != 0;

		if (used[i]) continue;
		if (!c->dead && live) cell_escape_mark(st, c);
	}
}

static int pred_has_dead_cell (BlockState *ps, int32_t id)
{
	for (uint32_t i = 0; i < ps->exit_ncell; i++)
		if ((int32_t)ps->exit_cells[i].ident == id && ps->exit_cells[i].dead)
			return 1;
	return 0;
}

static void merge_pred_dead (FnState *st, uint32_t p, uint32_t r)
{
	BlockState *ps = st->bs + p;
	Repr *a = st->regs + r;
	Repr *x = ps->out + r;
	int32_t pid = a->prov >= 0 ? a->prov : a->derived;
	int32_t xid = x->prov >= 0 ? x->prov : x->derived;

	if (pid >= 0 && pid == xid && a->dead != x->dead) {
		a->may_dead = 1;
		st->d->idents[pid].may_released = 1;
		st->d->idents[pid].released = 0;
	} else if ((pid < 0) != (xid < 0)) {
		Repr *live = pid >= 0 ? a : x;
		int32_t id = pid >= 0 ? pid : xid;
		int absent_dead = 0;

		if (pid >= 0) {
			absent_dead = pred_has_dead_cell(ps, id);
		} else {
			for (uint32_t i = 0; i < st->ncell; i++)
				if ((int32_t)st->cells[i].ident == id && st->cells[i].dead)
					absent_dead = 1;
		}
		if (!live->dead && absent_dead) {
			a->prov = id;
			a->derived = -1;
			a->dead = 0;
			a->may_dead = 1;
			st->d->idents[id].may_released = 1;
			st->d->idents[id].released = 0;
		}
	}
}

static int merge_null_pref (FnState *st, Repr *a, Repr *x, BlockState *ps, int32_t pid, int32_t xid)
{
	if (pid >= 0 && xid < 0 && repr_is_null(x, ps->out, st->nn)) {
		st->d->idents[pid].may_null = 1;
		a->prov = pid;
		a->derived = -1;
		a->dead = 0;
		return 1;
	}
	if (xid >= 0 && pid < 0 && repr_is_null(a, st->regs, st->nn)) {
		st->d->idents[xid].may_null = 1;
		repr_clear(a);
		a->prov = xid;
		return 1;
	}
	return 0;
}

static int merge_pred_keep (FnState *st, uint32_t p, uint32_t r)
{
	BlockState *ps = st->bs + p;
	Repr *a = st->regs + r;
	Repr *x = ps->out + r;
	int32_t pid = a->prov >= 0 ? a->prov : a->derived;
	int32_t xid = x->prov >= 0 ? x->prov : x->derived;

	if (merge_null_pref(st, a, x, ps, pid, xid)) return -2;
	if (pid >= 0 && pid == xid) {
		a->prov = pid;
		a->derived = -1;
		a->dead = 0;
		return -2;
	}
	if (same_slot_stack(st, r, pid, xid)) {
		st->d->idents[xid].escaped = 0;
		a->prov = pid;
		a->derived = -1;
		a->dead = 0;
		return -2;
	}
	int keep = heap_merge_pair(st, st->fn->reg_types[r], pid, xid);

	if (keep >= 0) {
		a->prov = keep;
		a->derived = -1;
		a->dead = 0;
		return -2;
	}
	if (pid >= 0 && defer_snap_id(st, pid) && !st->d->idents[pid].escaped)
		return pid;
	if (xid >= 0 && defer_snap_id(st, xid) && !st->d->idents[xid].escaped)
		return xid;
	return -1;
}

static int merge_pred_loop_copy (FnState *st, uint32_t p, int32_t xid)
{
	if (xid < 0 || st->d->idents[xid].alias_of < 0) return 0;
	if (st->d->idents[xid].birth >= st->count) return 0;
	return st->block_of[st->d->idents[xid].birth] == p;
}

static void join_escape_ident (FnState *st, int32_t id, int32_t keep)
{
	if (id < 0 || id == keep) return;
	st->d->idents[id].unproven = 1;
	if (st->d->idents[id].alias_of >= 0) st->d->idents[id].dropped = 1;
	if (!st->d->idents[id].escape_why)
		st->d->idents[id].escape_why = ESC_WHY_JOIN;
}

static void merge_keep_alias (FnState *st, Repr *a, int32_t keep)
{
	if (keep < 0) return;
	st->d->idents[keep].escaped = 0;
	a->prov = keep;
}

static void merge_pred_join (FnState *st, uint32_t p, uint32_t r)
{
	BlockState *ps = st->bs + p;
	Repr *a = st->regs + r;
	Repr *x = ps->out + r;
	int32_t pid = a->prov >= 0 ? a->prov : a->derived;
	int32_t xid = x->prov >= 0 ? x->prov : x->derived;
	int32_t keep = merge_pred_keep(st, p, r);

	if (keep == -2) return;
	int skip_xid = pid < 0 && merge_pred_loop_copy(st, p, xid);

	escape_repr(st, a, st->root_init);
	if (!skip_xid) escape_repr(st, x, ps->out_root);
	repr_clear(a);
	st->use_k[r] = 0;
	if (skip_xid) {
		merge_keep_alias(st, a, keep);
		return;
	}
	join_escape_ident(st, pid, keep);
	join_escape_ident(st, xid, keep);
	merge_keep_alias(st, a, keep);
}

static void merge_pred (FnState *st, uint32_t b, uint32_t p)
{
	BlockState *ps = st->bs + p;
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *a = st->regs + r;
		Repr *x = ps->out + r;

		if (repr_eq(a, x)) continue;
		if (!(li[r >> 6] & (1ull << (r & 63))))
			merge_pred_dead(st, p, r);
		else
			merge_pred_join(st, p, r);
	}
	merge_roots(st, b, ps->out_root);
	merge_cells(st, b, ps->out_cells, ps->out_ncell);
}
static void load_entry_state (FnState *st)
{
	BlockState *bs = st->bs;

	memcpy(st->regs, bs->in, sizeof(Repr) * st->nn);
	memcpy(st->use_k, bs->in_use, sizeof(uint32_t) * st->nn);
	memcpy(st->root_init, bs->in_root, sizeof(int32_t) * st->nn);
	memcpy(st->cells, bs->in_cells, sizeof(Cell) * bs->in_ncell);
	st->ncell = bs->in_ncell;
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
		if (!(li[r >> 6] & (1ull << (r & 63))) && !defer_home_reg(st, r)
			&& (st->record || param_slot_of(st, r) < 0))
			repr_clear(st->regs + r);
}

static int state_diff (FnState *st, StateView *v)
{
	Repr *regs = v->regs;
	uint32_t *use = v->use;
	int32_t *roots = v->roots;
	Cell *cells = v->cells;
	uint32_t ncell = v->ncell;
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

static void state_store (FnState *st, StateView *v)
{
	memcpy(v->regs, st->regs, sizeof(Repr) * st->nn);
	memcpy(v->use, st->use_k, sizeof(uint32_t) * st->nn);
	memcpy(v->roots, st->root_init, sizeof(int32_t) * st->nn);
	memcpy(v->cells, st->cells, sizeof(Cell) * st->ncell);
	v->ncell = st->ncell;
}

static int save_in (FnState *st, uint32_t b)
{
	BlockState *bs = st->bs + b;

	ensure_block(st, b);
	StateView v = { .regs = bs->in, .use = bs->in_use, .roots = bs->in_root,
			.cells = bs->in_cells, .ncell = bs->in_ncell };

	if (!state_diff(st, &v)) return 0;
	state_store(st, &v);
	bs->in_ncell = v.ncell;
	return 1;
}

int save_out (FnState *st, uint32_t b)
{
	BlockState *bs = st->bs + b;

	ensure_block(st, b);
	StateView v = { .regs = bs->out, .use = bs->out_use, .roots = bs->out_root,
			.cells = bs->out_cells, .ncell = bs->out_ncell };

	if (!state_diff(st, &v)) return 0;
	state_store(st, &v);
	bs->out_ncell = v.ncell;
	return 1;
}

static void add_edge_row (FnState *st, RowSpec *r)
{
	int blocked = 0;

	r->edge = 1;
	if (!r->cell && defer_ident_redefined(st, r->id, r->point + 1, r->reg)) return;
	add_defer_rows(st, r, &blocked);
	if (blocked || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	uint32_t ac = st->d->insert_count;

	add_row(st, r);
	if (st->d->insert_count > ac) {
		st->d->inserts[st->d->insert_count - 1].edge = 1;
		if (r->dropped) st->d->inserts[st->d->insert_count - 1].skip_destroy = 1;
	}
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

int entry_row_exists (FnState *st, uint32_t b, int32_t id)
{
	uint32_t bstart = st->cfg.blocks[b].start - st->start;

	return row_hash_has_point(st, bstart, id);
}

typedef struct EdgeCtx {
	BlockState *ps;
	uint32_t p;
	uint32_t b;
	uint32_t lo;
	uint32_t hi;
	uint32_t point;
	uint8_t before;
} EdgeCtx;

static int edge_death_skip (FnState *st, EdgeCtx *cx, int32_t id)
{
	return st->d->idents[id].dropped || st->d->idents[id].exit_scheduled
			|| (st->d->idents[id].escaped && !st->d->idents[id].may_released)
			|| st->d->idents[id].in_container
			|| has_live_alias(st, id)
			|| holder_live_in(st, cx->b, id)
			|| entry_row_exists(st, cx->b, id)
			|| snap_param_cell(st, cx->ps, id)
			|| pred_row_covers(st, id, cx->lo, cx->hi);
}

static int edge_death_place (FnState *st, EdgeCtx *cx)
{
	CfgBlock *blk = st->cfg.blocks + cx->p;

	cx->point = cx->hi - 1;
	cx->before = 1;
	if (!blk->reachable || !blk->count) return 0;
	if (edge_place_ok(st, cx->p, cx->b, &cx->before, &cx->point)) return 1;
	if (st->pred_start[cx->b + 1] - st->pred_start[cx->b] != 1) return 0;
	cx->point = st->cfg.blocks[cx->b].start - st->start;
	cx->before = st->ir->instrs[st->start + cx->point].op == IR_LABEL ? 0 : 1;
	return 1;
}

static void edge_deaths_regs (FnState *st, EdgeCtx *cx)
{
	uint64_t *li = st->cfg.blocks[cx->b].live_in;

	if (!cx->ps->exit_regs) return;
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *er = cx->ps->exit_regs + r;
		int32_t id = er->prov;

		if (id < 0 || er->dead || (li[r >> 6] & (1ull << (r & 63)))) continue;
		if (st->d->idents[id].owner_id >= 0) continue;
		if (edge_death_skip(st, cx, id)) continue;
		RowSpec rs = { .id = id, .reg = r, .point = cx->point, .before = cx->before };

		add_edge_row(st, &rs);
	}
}

static void edge_deaths_cells (FnState *st, EdgeCtx *cx)
{
	uint64_t *li = st->cfg.blocks[cx->b].live_in;

	for (uint32_t i = 0; i < cx->ps->exit_ncell; i++) {
		Cell *c = cx->ps->exit_cells + i;
		int32_t id = (int32_t)c->ident;

		if (c->dead || (li[c->root >> 6] & (1ull << (c->root & 63)))) continue;
		if (st->d->idents[c->ident].owner_id >= 0) continue;
		if (c->param || (c->space == 1 && param_slot_of(st, c->root) >= 0)) continue;
		if (edge_death_skip(st, cx, id)) continue;
		RowSpec rs = { .id = id, .reg = c->root, .cell = 1, .off = c->off,
				.point = cx->point, .before = cx->before, .space = c->space };

		add_edge_row(st, &rs);
	}
}

static void edge_deaths (FnState *st, uint32_t b)
{
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		EdgeCtx cx = { .ps = st->bs + p, .p = p, .b = b,
				.lo = blk->start - st->start,
				.hi = blk->start - st->start + blk->count };

		if (!edge_death_place(st, &cx)) continue;
		edge_deaths_regs(st, &cx);
		edge_deaths_cells(st, &cx);
	}
}
static void may_dead_merge (FnState *st, uint32_t r, int32_t id)
{
	st->d->idents[id].may_released = 1;
	st->d->idents[id].released = 0;
	if (!defer_snap_id(st, id)) st->d->idents[id].escaped = 1;
	if (st->regs[r].prov < 0) {
		st->regs[r].prov = id;
		st->regs[r].dead = 0;
	}
	st->regs[r].may_dead = 1;
}

static void may_dead_scan_pair (FnState *st, uint32_t r, uint32_t first, uint32_t p)
{
	Repr *base = (st->bs + first)->exit_regs;
	Repr *other = (st->bs + p)->exit_regs;

	if (!base || !other) return;
	int32_t id1 = base[r].prov >= 0 ? base[r].prov : base[r].derived;
	int32_t id2 = other[r].prov >= 0 ? other[r].prov : other[r].derived;

	if (id1 >= 0 && id1 == id2 && base[r].dead != other[r].dead)
		may_dead_merge(st, r, id1);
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

		if (p == first || !st->cfg.blocks[p].reachable
				|| !st->processed[p]) continue;
		for (uint32_t r = 0; r < st->nn; r++)
			may_dead_scan_pair(st, r, first, p);
	}
}

static void repr_lub (Repr *a, const Repr *b)
{
	uint8_t dead = a->dead && b->dead;
	uint8_t may_dead = a->may_dead || b->may_dead || (a->dead != b->dead);

	if (a->prov != b->prov) a->prov = -1;
	if (a->derived != b->derived) a->derived = -1;
	if (a->alias != b->alias) a->alias = -1;
	if (a->load_root != b->load_root) a->load_root = -1;
	if (a->alias_off != b->alias_off) a->alias_off = 0;
	if (a->load_off != b->load_off) a->load_off = 0;
	if (a->class_ret != b->class_ret) a->class_ret = -1;
	if (a->gref != b->gref) a->gref = -1;
	if (a->origin != b->origin) a->origin = -1;
	if (a->fn_of != b->fn_of) a->fn_of = -1;
	if (a->pre_head != b->pre_head) a->pre_head = -1;
	if (!a->is_const || !b->is_const || a->const_val != b->const_val) {
		a->is_const = 0;
		a->const_val = 0;
	}
	a->dead = dead;
	a->may_dead = may_dead;
	a->from_call |= b->from_call;
	a->cast_loss |= b->cast_loss;
	a->dyn_off |= b->dyn_off;
}

static void in_lub (FnState *st, uint32_t b)
{
	BlockState *bs = st->bs + b;

	for (uint32_t r = 0; r < st->nn; r++) {
		repr_lub(st->regs + r, bs->in + r);
		if (bs->in_use[r] > st->use_k[r]) st->use_k[r] = bs->in_use[r];
		if (bs->in_root[r] != st->root_init[r]) st->root_init[r] = -1;
	}
}

int merge_in (FnState *st, uint32_t b)
{
	uint32_t first = CFG_NO_BLOCK;
	BlockState *bs = st->bs + b;
	int all_proc = 1;

	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1]; i++) {
		uint32_t p = st->preds[i];

		if (st->cfg.blocks[p].reachable && st->processed[p]) {
			first = p;
			break;
		}
	}
	
	if (first == CFG_NO_BLOCK) return -1;
	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1] && all_proc; i++) {
		uint32_t p = st->preds[i];

		if (st->cfg.blocks[p].reachable && !st->processed[p]) all_proc = 0;
	}
	load_pred(st, first);
	merge_roots(st, b, (st->bs + first)->out_root);
	for (uint32_t i = st->pred_start[b]; i < st->pred_start[b + 1]; i++) {
		uint32_t p = st->preds[i];

		if (p == first || !st->cfg.blocks[p].reachable || !st->processed[p])
			continue;
		merge_pred(st, b, p);
	}
	may_dead_scan(st, b);
	entry_deaths(st, b);
	if (st->record) edge_deaths(st, b);
	if (bs->in_final && !st->in_defer_body && !st->record) in_lub(st, b);
	filter_live_in(st, b);
	if (all_proc) bs->in_final = 1;
	return save_in(st, b);
}

void run_block_instrs (FnState *st, uint32_t b)
{
	CfgBlock *blk = st->cfg.blocks + b;
	BlockState *bs = st->bs + b;

	ensure_block(st, b);
	memcpy(st->regs, bs->in, sizeof(Repr) * st->nn);
	memcpy(st->use_k, bs->in_use, sizeof(uint32_t) * st->nn);
	memcpy(st->root_init, bs->in_root, sizeof(int32_t) * st->nn);
	memcpy(st->cells, bs->in_cells, sizeof(Cell) * bs->in_ncell);
	st->ncell = bs->in_ncell;
	st->bstart = blk->start - st->start;
	st->bend = st->bstart + blk->count;
	st->arg_n = 0;
	st->dyn_slot_n = 0;
	for (uint32_t k = st->bstart; k < st->bend; k++) analyze_instr(st, k);
	memcpy(bs->exit_regs, st->regs, sizeof(Repr) * st->nn);
	memcpy(bs->exit_cells, st->cells, sizeof(Cell) * st->ncell);
	bs->exit_ncell = st->ncell;
}

void run_block (FnState *st, uint32_t b)
{
	run_block_instrs(st, b);
	block_exit(st, b);
}

typedef struct SolveWork {
	uint32_t *queue;
	uint8_t *inq;
	uint32_t cap;
	uint32_t head;
	uint32_t tail;
} SolveWork;

static void solve_push (SolveWork *w, uint32_t b)
{
	if (w->inq[b]) return;
	w->queue[w->tail] = b;
	w->tail = (w->tail + 1) % w->cap;
	w->inq[b] = 1;
}

static void solve_push_succs (FnState *st, SolveWork *w, uint32_t b)
{
	CfgBlock *blk = st->cfg.blocks + b;

	for (uint32_t i = 0; i < blk->succ_count; i++) {
		uint32_t s = blk->succ[i];

		if (st->cfg.blocks[s].reachable) solve_push(w, s);
	}
}

void solve_fn (FnState *st)
{
	SolveWork w;

	w.cap = st->block_n + 1;
	w.queue = alloc_bytes(st->ir, sizeof(uint32_t) * w.cap);
	w.inq = alloc_bytes(st->ir, st->block_n ? st->block_n : 1);
	w.head = 0;
	w.tail = 0;
	for (uint32_t b = 0; b < st->block_n; b++)
		if (st->cfg.blocks[b].reachable) solve_push(&w, b);
	while (w.head != w.tail) {
		uint32_t b = w.queue[w.head];
		int merged;
		int changed;
		int first;

		w.head = (w.head + 1) % w.cap;
		w.inq[b] = 0;
		merged = b ? merge_in(st, b) : 0;
		if (merged < 0) continue;
		run_block(st, b);
		changed = save_out(st, b);
		first = !st->processed[b];
		st->processed[b] = 1;
		if (changed || first) solve_push_succs(st, &w, b);
	}
}

void record_fn (FnState *st)
{
	st->record = 1;
	for (uint32_t b = 0; b < st->block_n; b++) {
		if (!st->cfg.blocks[b].reachable) continue;
		if (b == 0) load_entry_state(st);
		else if (merge_in(st, b) < 0) continue;
		run_block(st, b);
	}
	st->record = 0;
}

void destroy_build_preds (FnState *st)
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

void ensure_block (FnState *st, uint32_t b)
{
	IR *ir = st->ir;
	uint32_t n = st->nn;
	BlockState *bs = st->bs + b;

	if (bs->in) return;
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
	destroy_init_state(st, bs->in, bs->in_use, bs->in_root);
	destroy_init_state(st, bs->out, bs->out_use, bs->out_root);
}

static void build_use_lists (FnState *st, uint32_t *cursor)
{
	IR *ir = st->ir;

	st->use_start = alloc_bytes(ir, sizeof(uint32_t) * (st->nn + 1));
	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = ir->instrs + st->start + k;

		if (in->src1 < st->nn) st->use_start[in->src1 + 1]++;
		if (in->src2 < st->nn) st->use_start[in->src2 + 1]++;
		if (in->op == IR_SELECT && in->cond < st->nn)
			st->use_start[in->cond + 1]++;
	}
	for (uint32_t r = 0; r < st->nn; r++) {
		st->use_start[r + 1] += st->use_start[r];
		cursor[r] = st->use_start[r];
	}
	st->use_list = alloc_bytes(ir,
			sizeof(uint32_t) * (st->use_start[st->nn] ? st->use_start[st->nn] : 1));
	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = ir->instrs + st->start + k;

		if (in->src1 < st->nn) st->use_list[cursor[in->src1]++] = k;
		if (in->src2 < st->nn) st->use_list[cursor[in->src2]++] = k;
		if (in->op == IR_SELECT && in->cond < st->nn)
			st->use_list[cursor[in->cond]++] = k;
	}
	st->load_pos = alloc_minus1(ir, st->count ? st->count : 1);
}

static void alloc_state_tables (FnState *st)
{
	IR *ir = st->ir;

	st->bs = alloc_bytes(ir, sizeof(BlockState) * st->block_n);
	st->processed = alloc_bytes(ir, st->block_n);
	st->regs = arena_alloc(ir->arena, sizeof(Repr) * st->nn);
	st->use_k = arena_alloc(ir->arena, sizeof(uint32_t) * st->nn);
	st->root_init = arena_alloc(ir->arena, sizeof(int32_t) * st->nn);
	st->reg_names = alloc_bytes(ir, sizeof(char *) * st->nn);
	st->reg_name_lens = alloc_bytes(ir, sizeof(uint16_t) * st->nn);
	st->root_ids = alloc_minus1(ir, st->nn);
	st->root_site = alloc_minus1(ir, st->count ? st->count : 1);
	st->root_gen = alloc_bytes(ir, sizeof(uint32_t) * st->nn);
	st->heap_at = alloc_minus1(ir, st->count);
	st->block_of = alloc_bytes(ir, sizeof(uint32_t) * st->count);
	st->seen = alloc_bytes(ir, st->block_n);
	st->stk = arena_alloc(ir->arena, sizeof(uint32_t) * st->block_n);
	st->cells = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
	st->args = alloc_bytes(ir, sizeof(Pending) * st->count);
	st->def_start = alloc_bytes(ir, sizeof(uint32_t) * (st->nn + 1));
	st->def_list = alloc_bytes(ir, sizeof(uint32_t) * st->count);
	uint32_t *cursor = alloc_bytes(ir, sizeof(uint32_t) * (st->nn ? st->nn : 1));

	for (uint32_t k = 0; k < st->count; k++) {
		uint32_t dst = ir->instrs[st->start + k].dst;

		if (dst < st->nn) st->def_start[dst + 1]++;
	}
	for (uint32_t r = 0; r < st->nn; r++) {
		st->def_start[r + 1] += st->def_start[r];
		cursor[r] = st->def_start[r];
	}
	for (uint32_t k = 0; k < st->count; k++) {
		uint32_t dst = ir->instrs[st->start + k].dst;

		if (dst < st->nn) st->def_list[cursor[dst]++] = k;
	}
	build_use_lists(st, cursor);
}

void build_load_pos (FnState *st)
{
	IR *ir = st->ir;

	if (!st->load_pos || !st->use_start) return;
	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = ir->instrs + st->start + k;
		uint32_t reg = in->dst;

		if ((in->op != IR_LD_GLOBAL && in->op != IR_LD_PTR
				&& in->op != IR_LD_LOCAL) || reg >= st->nn)
			continue;
		CfgBlock *blk = st->cfg.blocks + st->block_of[k];
		uint32_t bend = blk->start - st->start + blk->count;
		uint32_t use = list_next_after(st->use_start, st->use_list, reg, k);
		uint32_t def = list_next_after(st->def_start, st->def_list, reg, k);

		if (use == NO_NODE || use >= bend || (def != NO_NODE && def < use))
			continue;
		uint32_t lo = st->use_start[reg];
		uint32_t hi = st->use_start[reg + 1];
		while (lo < hi) {
			uint32_t mid = lo + (hi - lo) / 2;

			if (st->use_list[mid] < use) lo = mid + 1;
			else hi = mid;
		}
		if (lo < st->use_start[reg + 1] && st->use_list[lo] == use)
			st->load_pos[k] = (int32_t)lo;
	}
}

static int compute_elem_stride (FnState *st)
{
	int any_class_elem = 0;

	st->elem_stride = 0;
	for (uint32_t r = 0; r < st->nn; r++) {
		TypeId t = st->fn->reg_types[r];
		uint32_t leaves = 1;

		if (type_kind(t) != TK_ARRAY) continue;
		while (type_kind(t) == TK_ARRAY) {
			leaves *= types[t].count ? types[t].count : 1;
			t = types[t].base;
		}
		if (type_kind(t) == TK_CLASS) {
			any_class_elem = 1;
			if (leaves > st->elem_stride) st->elem_stride = leaves;
		}
	}
	if (!st->elem_stride) st->elem_stride = 1;
	return any_class_elem;
}

static void alloc_elem_ids (FnState *st)
{
	st->elem_any = (uint8_t)compute_elem_stride(st);
}

static uint32_t state_pcell_stride (FnState *st)
{
	IR *ir = st->ir;
	uint32_t stride = 1;

	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = ir->instrs + st->start + k;

		if (in->op == IR_CALL && in->target < ir->fn_count
				&& ir->fns[in->target].param_count > stride)
			stride = ir->fns[in->target].param_count;
	}
	return stride;
}

static uint32_t state_defer_count (FnState *st)
{
	IR *ir = st->ir;
	uint32_t n = 0;

	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].fn == st->fidx) n++;
	return n;
}

static uint64_t state_bytes_extra (FnState *st, uint64_t count)
{
	uint32_t words = (st->nn + 63) / 64;
	uint64_t bytes = (uint64_t)st->block_n * words * sizeof(uint64_t)
		+ (uint64_t)words * sizeof(uint64_t);

	bytes += count * (sizeof(CfgBlock) + sizeof(uint32_t));
	bytes += (uint64_t)st->cfg.lcount * 2 * sizeof(uint32_t);
	for (uint32_t k = 0; k < st->count; k++) {
		if (st->ir->instrs[st->start + k].op == IR_CALL_IND) {
			bytes += (uint64_t)st->nn * (2 * INDIRECT_CAP * sizeof(uint32_t)
					+ 2 * sizeof(uint32_t) + 3)
				+ count * (INDIRECT_CAP * sizeof(uint32_t)
					+ 2 * sizeof(uint32_t));
			break;
		}
	}
	return bytes;
}

static uint64_t state_bytes (FnState *st)
{
	uint32_t ret_stride = st->d->ret_stride_max;
	uint32_t fn_rets = fn_ret_count(st->ir, st->fn);
	uint32_t pcell_stride = state_pcell_stride(st);
	uint32_t defers = state_defer_count(st);
	int any_elem = compute_elem_stride(st);
	uint64_t count = st->count ? st->count : 1;
	uint64_t field_cap = 64;

	if (ret_stride < fn_rets) ret_stride = fn_rets;
	if (!ret_stride) ret_stride = 1;
	while (field_cap < (uint64_t)st->nn * 2 + 16) field_cap *= 2;
	uint64_t bytes = (uint64_t)st->block_n * (sizeof(BlockState)
			+ 3 * sizeof(Cell) * CELL_CAP + sizeof(uint8_t) * 2
			+ sizeof(uint32_t));
	bytes += (uint64_t)st->block_n * st->nn
			* (3 * sizeof(Repr) + 2 * sizeof(uint32_t) + 2 * sizeof(int32_t));
	bytes += (uint64_t)st->nn * (sizeof(Repr) + sizeof(char *)
			+ sizeof(uint16_t) + sizeof(uint8_t) + 4 * sizeof(uint32_t)
			+ 3 * sizeof(int32_t));
	bytes += count * (6 * sizeof(int32_t) + sizeof(Pending)
			+ (uint64_t)ret_stride * sizeof(int32_t)
			+ (uint64_t)pcell_stride * sizeof(int32_t)
			+ 3 * sizeof(uint32_t))
		+ (uint64_t)st->nn * 2 * sizeof(uint32_t);
	bytes += field_cap * (sizeof(int32_t) + sizeof(uint32_t) + sizeof(int64_t));
	if (any_elem) bytes += (uint64_t)st->nn * st->elem_stride * sizeof(int32_t);
	bytes += sizeof(Cell) * CELL_CAP;
	bytes += (uint64_t)defers * (4 * sizeof(uint32_t) + sizeof(int32_t)
			+ sizeof(uint8_t) + 4 * sizeof(void *));
	bytes += (uint64_t)defers * st->nn
			* (sizeof(Repr) + sizeof(uint32_t) + sizeof(int32_t));
	bytes += (uint64_t)defers * sizeof(Cell) * CELL_CAP;
	return bytes + state_bytes_extra(st, count);
}

static void alloc_state_ids (FnState *st)
{
	IR *ir = st->ir;

	st->ret_stride = st->d->ret_stride_max;
	if (st->ret_stride < fn_ret_count(ir, st->fn))
		st->ret_stride = fn_ret_count(ir, st->fn);
	if (!st->ret_stride) st->ret_stride = 1;
	alloc_elem_ids(st);
	st->field_cap = 64;
	while (st->field_cap < st->nn * 2 + 16) st->field_cap *= 2;
	st->field_ids = alloc_minus1(ir, st->field_cap);
	st->field_roots = alloc_bytes(ir, sizeof(uint32_t) * st->field_cap);
	st->field_offs = arena_alloc(ir->arena, sizeof(int64_t) * st->field_cap);
	st->dyn_ids = alloc_minus1(ir, st->nn ? st->nn : 1);
	st->dyn_state = alloc_bytes(ir, st->nn ? st->nn : 1);
	st->dyn_slots = arena_alloc(ir->arena, sizeof(DynSlot) * DYN_SLOT_CAP);
}

static void alloc_state_defers (FnState *st)
{
	IR *ir = st->ir;

	st->defer_at = alloc_minus1(ir, st->count ? st->count : 1);
	st->defer_id_at = alloc_minus1(ir, st->count ? st->count : 1);
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].fn == st->fidx) st->defer_n++;
	if (!st->defer_n) return;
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
		if (ir->defers[i].fn != st->fidx) continue;
		st->defer_list[slot] = i;
		uint32_t rel = ir->defers[i].body_start - st->start;

		if (rel > 0 && rel <= st->count) st->defer_at[rel - 1] = (int32_t)slot;
		st->snap_regs[slot] = arena_alloc(ir->arena, sizeof(Repr) * st->nn);
		st->snap_use[slot] = arena_alloc(ir->arena, sizeof(uint32_t) * st->nn);
		st->snap_roots[slot] = arena_alloc(ir->arena, sizeof(int32_t) * st->nn);
		st->snap_cells[slot] = arena_alloc(ir->arena, sizeof(Cell) * CELL_CAP);
		slot++;
	}
}

int alloc_states (FnState *st)
{
	if (state_bytes(st) > STATE_CAP) return 0;
	alloc_state_tables(st);
	alloc_state_ids(st);
	alloc_state_defers(st);
	destroy_init_state(st, st->regs, st->use_k, st->root_init);
	if (st->block_n) {
		ensure_block(st, 0);
		if (st->fn->sret != NO_REG && st->fn->sret < st->nn)
			st->bs[0].in[st->fn->sret].alias = ALIAS_SRET;
	}
	return 1;
}

void setup_cfg_blocks (FnState *st)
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
}

static void defer_live_regs (FnState *st, int32_t *dregs)
{
	IR *ir = st->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (df->fn != st->fidx || !df->smart || df->var_reg >= st->nn) continue;
		if (df->body_start <= st->start) continue;
		uint32_t k = df->body_start - 1u - st->start;

		if (k < st->count) dregs[k] = (int32_t)df->var_reg;
	}
}

static int live_solve_defer (FnState *st, uint64_t *live, uint64_t *tmp, uint32_t words, int32_t *dregs)
{
	Cfg *cfg = &st->cfg;
	IR *ir = st->ir;
	int again = 1;

	memset(live, 0, (size_t)st->block_n * words * sizeof(uint64_t));
	for (uint32_t b = 0; b < st->block_n; b++)
		cfg->blocks[b].live_in = live + (size_t)b * words;

	while (again) {
		again = 0;
		for (uint32_t b = st->block_n; b-- > 0;) {
			CfgBlock *blk = cfg->blocks + b;

			cfg_live_out(cfg, b, tmp, words);
			for (uint32_t i = blk->count; i-- > 0;) {
				uint32_t rel = (uint32_t)(blk->start + i - st->start);

				cfg_live_step_full(ir->instrs + blk->start + i, tmp);
				if (rel < st->count && dregs[rel] >= 0) {
					uint32_t r = (uint32_t)dregs[rel];

					tmp[r >> 6] |= 1ull << (r & 63);
				}
			}
			for (uint32_t w = 0; w < words; w++) {
				again |= tmp[w] != blk->live_in[w];
				blk->live_in[w] = tmp[w];
			}
		}
	}
	return again;
}

void setup_live (FnState *st)
{
	Cfg *cfg = &st->cfg;
	IR *ir = st->ir;
	uint32_t words = (st->nn + 63) / 64;
	uint64_t *live = arena_alloc(ir->arena, sizeof(uint64_t) * st->block_n * words);
	uint64_t *tmp = arena_alloc(ir->arena, sizeof(uint64_t) * words);
	int32_t *dregs = alloc_minus1(ir, st->count ? st->count : 1);

	cfg->live_full = 1;
	defer_live_regs(st, dregs);
	live_solve_defer(st, live, tmp, words, dregs);
}

