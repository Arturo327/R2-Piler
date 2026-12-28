#include "destroy/analysis.h"

static uint32_t row_hash_of (RowKey *k)
{
	uint32_t h = k->fn * 2654435761u;

	h ^= k->ident + 0x9E3779B9u + (h << 6) + (h >> 2);
	h ^= k->point + 0x9E3779B9u + (h << 6) + (h >> 2);
	h ^= k->defer * 40503u;
	h ^= (uint32_t)k->mode * 0x85EBCA6Bu ^ (uint32_t)k->before;
	return h;
}

static int row_key_eq (RowKey *a, RowKey *b)
{
	if (a->mode != b->mode || a->fn != b->fn || a->ident != b->ident
			|| a->point != b->point)
		return 0;
	if (a->mode == ROW_KEY_FULL)
		return a->defer == b->defer && a->before == b->before;
	return 1;
}

static uint32_t row_hash_slot (RowKey *tab, uint32_t cap, RowKey *key)
{
	uint32_t i = row_hash_of(key) & (cap - 1);

	while (tab[i].used && !row_key_eq(tab + i, key))
		i = (i + 1) & (cap - 1);
	return i;
}

static void row_hash_grow (FnState *st)
{
	RowKey *old = st->row_hash;
	uint32_t old_cap = st->row_hash_cap;
	uint32_t new_cap = old_cap * 2;
	RowKey *fresh = alloc_bytes(st->ir, sizeof(RowKey) * new_cap);

	for (uint32_t i = 0; i < old_cap; i++) {
		if (!old[i].used) continue;
		fresh[row_hash_slot(fresh, new_cap, old + i)] = old[i];
	}
	st->row_hash = fresh;
	st->row_hash_cap = new_cap;
}

static void row_hash_put (FnState *st, RowKey *key)
{
	if (st->row_hash_dirty) return;
	if (!st->row_hash) {
		st->row_hash_cap = 64;
		st->row_hash = alloc_bytes(st->ir, sizeof(RowKey) * st->row_hash_cap);
	}
	if ((st->row_hash_n + 1) * 10 > st->row_hash_cap * 7) row_hash_grow(st);
	uint32_t i = row_hash_slot(st->row_hash, st->row_hash_cap, key);

	if (!st->row_hash[i].used) {
		st->row_hash[i] = *key;
		st->row_hash[i].used = 1;
		st->row_hash_n++;
	}
}

static void row_hash_add_row (FnState *st, int32_t id, uint32_t point)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.mode = ROW_KEY_TRIPLE };

	row_hash_put(st, &key);
	if (point < st->count) {
		key.mode = ROW_KEY_BLOCK;
		key.point = st->block_of[point];
		row_hash_put(st, &key);
	}
}

static void row_hash_add_full (FnState *st, uint32_t defer, int32_t id, uint32_t point, uint8_t before)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.defer = defer, .mode = ROW_KEY_FULL, .before = before };

	row_hash_put(st, &key);
}

static void row_hash_rebuild (FnState *st)
{
	st->row_hash_dirty = 0;
	if (!st->row_hash) {
		st->row_hash_cap = 64;
		st->row_hash = alloc_bytes(st->ir, sizeof(RowKey) * st->row_hash_cap);
	}
	memset(st->row_hash, 0, sizeof(RowKey) * st->row_hash_cap);
	st->row_hash_n = 0;
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn != st->fidx) continue;
		row_hash_add_row(st, (int32_t)in->ident, in->point);
		if (in->defer != NO_DEFER)
			row_hash_add_full(st, in->defer, (int32_t)in->ident,
					in->point, in->before);
	}
}

static int row_hash_has (FnState *st, RowKey *key)
{
	if (st->row_hash_dirty) row_hash_rebuild(st);
	if (!st->row_hash) return 0;
	uint32_t i = row_hash_of(key) & (st->row_hash_cap - 1);

	while (st->row_hash[i].used) {
		if (row_key_eq(st->row_hash + i, key)) return 1;
		i = (i + 1) & (st->row_hash_cap - 1);
	}
	return 0;
}

int row_hash_has_point (FnState *st, uint32_t point, int32_t id)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.mode = ROW_KEY_TRIPLE };

	return row_hash_has(st, &key);
}

int row_hash_has_block (FnState *st, uint32_t b, int32_t id)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = b,
			.mode = ROW_KEY_BLOCK };

	return row_hash_has(st, &key);
}

static void row_point_fix (FnState *st, RowSpec *r)
{
	uint32_t point = r->point;

	if (point >= st->count) return;
	IRInstr *in = st->ir->instrs + st->start + point;
	if (r->before && (in->op == IR_CALL || in->op == IR_CALL_IND
			|| in->op == IR_ARG)) {
		while (point > 0 && st->ir->instrs[st->start + point - 1].op == IR_ARG)
			point--;
	} else if (!r->before && in->op == IR_ARG) {
		while (point < st->count
				&& st->ir->instrs[st->start + point].op == IR_ARG)
			point++;
	}
	r->point = point;
}

static void clear_insert_pre (Insertion *ins)
{
	ins->capture = 0;
	ins->arm_write = 0;
	ins->pre_idx = 0;
	ins->arm_global = 0;
	ins->arm_idx = 0;
}

void add_row (FnState *st, RowSpec *r)
{
	Destroyer *d = st->d;

	row_point_fix(st, r);
	if (d->insert_count >= d->insert_cap) {
		if (!d->insert_cap_warned) {
			d->insert_cap_warned = 1;
			error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ 1, 1, 1 },
					"ownership analysis ran out of insertion points;"
					" automatic destruction skipped for some values");
		}
		return;
	}
	if (d->idents[r->id].kind == IDENT_PARAM && !d->idents[r->id].owned) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = r->point;
	ins->ident = (uint32_t)r->id;
	ins->reg = r->reg;
	ins->birth = d->idents[r->id].birth;
	ins->off = r->off;
	ins->before = r->before;
	ins->cell = r->cell;
	ins->global = 0;
	ins->space = r->space;
	ins->edge = 0;
	ins->skip_destroy = 0;
	ins->sticky = r->sticky;
	ins->defer = NO_DEFER;
	ins->dyn_kill = 0;
	ins->dyn_reg = NO_REG;
	ins->dyn_type = TYPE_VOID;
	ins->guard = r->guard;
	ins->fields_only = 0;
	ins->pre_only = 0;
	clear_insert_pre(ins);
	row_hash_add_row(st, r->id, r->point);
}

static int defer_row_exists (FnState *st, uint32_t idx, int32_t id, uint32_t point, uint8_t before)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.defer = idx, .mode = ROW_KEY_FULL, .before = before };

	return row_hash_has(st, &key);
}

static int ident_referenced (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (!st->regs[r].dead && (st->regs[r].prov == id || st->regs[r].derived == id))
			return 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->root_init[r] == id || st->root_ids[r] == id) return 1;
	return 0;
}

static int alias_ref_child (FnState *st, int32_t id, int32_t excl, int32_t j)
{
	if (j < (int32_t)st->ident_mark || j == excl) return 0;
	Ident *c = st->d->idents + j;

	return c->fn == st->fidx && c->alias_of == id
			&& !c->dropped && !c->exit_scheduled;
}

static int has_referenced_alias (FnState *st, int32_t id, int32_t excl)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead) continue;
		if (alias_ref_child(st, id, excl, rp->prov)) return 1;
		if (alias_ref_child(st, id, excl, rp->derived)) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead
				&& alias_ref_child(st, id, excl, (int32_t)st->cells[i].ident))
			return 1;
	for (uint32_t r = 0; r < st->nn; r++) {
		if (alias_ref_child(st, id, excl, st->root_init[r])) return 1;
		if (alias_ref_child(st, id, excl, st->root_ids[r])) return 1;
	}
	return 0;
}

int has_live_alias (FnState *st, int32_t id)
{
	Destroyer *d = st->d;

	for (int32_t j = first_alias_child(st, id); j >= 0; j = next_alias_child(st, j)) {
		Ident *c = d->idents + j;

		if (c->alias_of == id && !c->dropped && !c->exit_scheduled) return 1;
	}
	return 0;
}

int alias_exit_pending (FnState *st, int32_t id, uint32_t k)
{
	Destroyer *d = st->d;

	for (int32_t j = first_alias_child(st, id); j >= 0; j = next_alias_child(st, j)) {
		Ident *c = d->idents + j;

		if (c->alias_of != id || c->dropped) continue;
		if (c->exit_scheduled) return 1;
		if (!ident_referenced(st, j)) continue;
		if (c->root >= st->nn
				|| !reg_live_out(st, st->block_of[k], c->root))
			return 1;
	}
	return 0;
}

typedef struct DeferRowCtx {
	RowSpec *r;
	int32_t id;
	int32_t aid;
	Ident *p;
	uint32_t bc;
	int releases;
	int escapes;
	int drops;
} DeferRowCtx;

static int defer_snap_same_root (FnState *st, IRDefer *df, uint32_t s, int32_t id)
{
	int32_t snap = st->snap_ident[s];

	if (!df->smart || snap < 0 || id < 0) return 0;
	if (df->var_reg >= st->nn) return 0;
	if (type_kind(type_repr(st->fn->reg_types[df->var_reg])) != TK_CLASS)
		return 0;
	Ident *sp = st->d->idents + snap;
	Ident *dp = st->d->idents + id;

	return sp->kind == IDENT_STACK && dp->kind == IDENT_STACK
			&& sp->root == df->var_reg && dp->root == df->var_reg;
}

static int destroy_self_defer (FnState *st, IRDefer *df)
{
	IR *ir = st->ir;
	uint32_t decl = st->fn->decl;

	if (!df->smart) return 0;
	if (decl == NO_NODE || decl >= ir->ast->count) return 0;
	if (!(ir->ast->nodes[decl].flags & NODE_FLAG_DESTROY)) return 0;
	if (!df->var_name || df->var_len != 4
			|| memcmp(df->var_name, "self", 4) != 0) return 0;
	for (uint32_t i = 0; i < st->fn->count; i++) {
		IRInstr *in = ir->instrs + st->fn->start + i;

		if (in->op == IR_PARAM && in->target == 0)
			return in->dst == df->var_reg;
	}
	return 0;
}

static void add_defer_self_ret_rows (FnState *st, DeferRowCtx *cx, uint32_t idx, uint32_t s)
{
	uint32_t bc = st->d->insert_count;

	for (uint32_t i = 0; i < st->fn->count; i++) {
		IRInstr *in = st->ir->instrs + st->fn->start + i;

		if (in->op != IR_RET) continue;
		if (defer_row_exists(st, idx, cx->id, i, 1)) continue;
		RowSpec rs = *cx->r;

		rs.point = i;
		rs.before = 1;
		add_row(st, &rs);
		if (st->d->insert_count == bc) continue;
		st->d->inserts[st->d->insert_count - 1].defer = idx;
		st->d->inserts[st->d->insert_count - 1].edge = 0;
		row_hash_add_full(st, idx, cx->id, i, 1);
		bc = st->d->insert_count;
	}
	st->ir->defers[idx].fired = 1;
	(void)s;
}

static int defer_insert_row (FnState *st, DeferRowCtx *cx, uint32_t idx, IRDefer *df)
{
	if (defer_row_exists(st, idx, cx->id, cx->r->point, cx->r->before))
		return 0;
	add_row(st, cx->r);
	if (st->d->insert_count == cx->bc) return 0;
	st->d->inserts[st->d->insert_count - 1].defer = idx;
	st->d->inserts[st->d->insert_count - 1].edge = cx->r->edge;
	row_hash_add_full(st, idx, cx->id, cx->r->point, cx->r->before);
	df->fired = 1;
	if (df->body_releases) cx->releases = 1;
	if (df->body_escapes) cx->escapes = 1;
	cx->bc = st->d->insert_count;
	return 1;
}

static int add_defer_row_one (FnState *st, DeferRowCtx *cx, uint32_t s)
{
	uint32_t idx = st->defer_list[s];
	IRDefer *df = st->ir->defers + idx;
	int exact = st->snap_ident[s] == cx->id || st->snap_ident[s] == cx->aid;

	if (!df->smart) return 0;
	df->conditional = 1;
	if (!exact && !defer_snap_same_root(st, df, s, cx->id)) return 0;
	if (!defer_reg_dominates(st, df, cx->r->point, cx->r->before))
		df->conditional = 1;
	else if (!exact) return 0;
	if (cx->aid == cx->id && st->snap_ident[s] == cx->id
			&& has_live_alias(st, cx->id))
		return 0;
	TypeKind dtk = type_kind(type_repr(df->var_type));

	if ((dtk == TK_SLICE || dtk == TK_STRUCT || dtk == TK_ARRAY)
			&& df->var_reg < st->nn
			&& st->snap_gen[s] != st->root_gen[df->var_reg]
			&& (st->snap_ident[s] == cx->id || st->snap_ident[s] == cx->aid))
		return 0;
	if (df->body_drops) cx->drops = 1;
	if (cx->aid != cx->id && st->snap_ident[s] == cx->aid) {
		if (st->snap_gen[s] != cx->p->alias_gen
				&& !same_family_ident(st, cx->id, cx->aid)) return 0;
		if (has_referenced_alias(st, cx->aid, cx->id)) return 0;
	} else if (!exact && cx->aid == cx->id && df->var_reg < st->nn
			&& st->snap_gen[s] != st->root_gen[df->var_reg]) {
		return 0;
	}
	if (destroy_self_defer(st, df)) {
		add_defer_self_ret_rows(st, cx, idx, s);
		if (df->body_releases) cx->releases = 1;
		if (df->body_escapes) cx->escapes = 1;
		cx->bc = st->d->insert_count;
		return 1;
	}
	return defer_insert_row(st, cx, idx, df);
}

int add_defer_rows (FnState *st, RowSpec *r, int *blocked)
{
	Destroyer *d = st->d;

	if (blocked) *blocked = 0;
	r->dropped = 0;
	if (d->idents[r->id].escaped || d->idents[r->id].released) return 0;
	int32_t aid = r->id;

	while (d->idents[aid].alias_of >= 0 && aid != d->idents[aid].alias_of)
		aid = d->idents[aid].alias_of;
	DeferRowCtx cx = { .r = r, .id = r->id, .aid = aid, .p = d->idents + r->id };
	int added = 0;

	cx.bc = d->insert_count;
	for (uint32_t s = 0; s < st->defer_n; s++)
		added += add_defer_row_one(st, &cx, s);
	if (cx.releases) d->idents[r->id].released = 1;
	if (cx.drops) {
		d->idents[r->id].dropped = 1;
		r->dropped = 1;
	}
	if (blocked) *blocked = (cx.releases || cx.escapes) != 0;
	return added;
}

int plain_row_exists (FnState *st, RowSpec *r)
{
	row_point_fix(st, r);
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && in->defer == NO_DEFER
				&& (int32_t)in->ident == r->id && in->point == r->point
				&& in->before == r->before)
			return 1;
	}
	return 0;
}

static int family_row_exists (FnState *st, int32_t id)
{
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn != st->fidx || in->defer != NO_DEFER) continue;
		if ((int32_t)in->ident == id) continue;
		if (same_family_ident(st, (int32_t)in->ident, id)) return 1;
	}
	return 0;
}

static void insert_point (FnState *st, RowSpec *dth, uint32_t *point, uint8_t *before)
{
	*point = dth->point;
	*before = dth->before;
	if (!*before) {
		death_point(st, dth->use_k, point, before);
		return;
	}
	while (*point > st->bstart
			&& st->ir->instrs[st->start + *point - 1].op == IR_ARG) (*point)--;
}

int add_defer_exec_row (FnState *st, int32_t id, uint32_t reg, uint32_t point, uint32_t idx)
{
	Destroyer *d = st->d;
	IRDefer *df = d->ir->defers + idx;

	if (defer_row_exists(st, idx, id, point, 1)) return 0;
	if (d->insert_count >= d->insert_cap) return 0;
	if (point >= st->count) point = st->count ? st->count - 1 : 0;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = point;
	ins->ident = (uint32_t)id;
	ins->reg = reg;
	ins->birth = d->idents[id].birth;
	ins->off = 0;
	ins->before = 1;
	ins->cell = 0;
	ins->global = 0;
	ins->space = 0;
	ins->edge = 0;
	ins->skip_destroy = 0;
	ins->sticky = 0;
	ins->snap_owned = 0;
	ins->snap_inited = 0;
	ins->defer = idx;
	ins->snap_destroy = NO_SYMBOL;
	ins->snap_release = NULL;
	ins->dyn_kill = 0;
	ins->dyn_reg = NO_REG;
	ins->dyn_type = TYPE_VOID;
	ins->guard = 0;
	ins->fields_only = 0;
	ins->pre_only = 0;
	clear_insert_pre(ins);
	row_hash_add_row(st, id, point);
	row_hash_add_full(st, idx, id, point, 1);
	df->fired = 1;
	return 1;
}

static int pre_only_exists (FnState *st, int32_t id, uint32_t point)
{
	Destroyer *d = st->d;

	for (uint32_t i = st->insert_mark; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;

		if (in->fn == st->fidx && in->pre_only && (int32_t)in->ident == id
				&& in->point == point)
			return 1;
	}
	return 0;
}

void add_pre_only_row (FnState *st, int32_t id, uint32_t reg, uint32_t point)
{
	Destroyer *d = st->d;

	if (!st->record || st->summary || id < 0) return;
	if (d->idents[id].pre_release < 0) return;
	if (pre_only_exists(st, id, point)) return;
	if (d->insert_count >= d->insert_cap) return;
	RowSpec rs = { .id = id, .reg = reg, .point = point, .before = 1,
			.owns = 1 };
	insert_point(st, &rs, &point, &rs.before);
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = point;
	ins->ident = (uint32_t)id;
	ins->reg = reg;
	ins->birth = d->idents[id].birth;
	ins->off = 0;
	ins->before = rs.before;
	ins->cell = 0;
	ins->global = 0;
	ins->space = 0;
	ins->edge = 0;
	ins->skip_destroy = 0;
	ins->sticky = 0;
	ins->snap_owned = 0;
	ins->snap_inited = 0;
	ins->defer = NO_DEFER;
	ins->snap_destroy = NO_SYMBOL;
	ins->snap_release = NULL;
	ins->dyn_kill = 0;
	ins->dyn_reg = NO_REG;
	ins->dyn_type = TYPE_VOID;
	ins->guard = 0;
	ins->fields_only = 0;
	ins->pre_only = 1;
	clear_insert_pre(ins);
}

void add_insert (FnState *st, RowSpec *dth)
{
	if (!st->record || dth->id < 0) return;
	if (!dth->force && st->d->idents[dth->id].in_container) return;
	if (!dth->owns) {
		st->d->idents[dth->id].escaped = 1;
		return;
	}
	uint32_t point;
	uint8_t before;

	insert_point(st, dth, &point, &before);
	uint32_t bc = st->d->insert_count;
	RowSpec rs = { .id = dth->id, .reg = dth->reg, .cell = dth->cell,
			.off = dth->off, .point = point, .before = before,
			.guard = dth->guard };
	rs.space = dth->space;
	rs.sticky = dth->sticky;
	int blocked = 0;

	add_defer_rows(st, &rs, &blocked);
	if (st->d->insert_count > bc) st->d->idents[dth->id].unproven = 0;
	if (blocked || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	if (has_live_alias(st, dth->id)) return;
	if (family_row_exists(st, dth->id)) return;
	if (plain_row_exists(st, &rs)) return;
	uint32_t ac = st->d->insert_count;

	add_row(st, &rs);
	if (st->d->insert_count > bc && !st->d->idents[dth->id].escaped)
		st->d->idents[dth->id].unproven = 0;
	if (st->d->insert_count > ac && rs.dropped)
		st->d->inserts[st->d->insert_count - 1].skip_destroy = 1;
	if (dth->force && st->d->insert_count > ac)
		st->d->inserts[st->d->insert_count - 1].edge = 1;
}
