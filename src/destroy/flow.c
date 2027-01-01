#include "destroy/analysis.h"

static void defer_propagate_origin (FnState *st, IRDefer *df, int32_t id)
{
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
}

void defer_cell_loc (FnState *st, IRDefer *df, uint32_t *root, int64_t *off, uint8_t *space)
{
	*root = df->var_reg;
	*off = df->var_off;
	*space = df->var_space;
	if (!df->cell_target || df->var_reg >= st->nn) return;
	uint32_t r = df->var_reg;
	Repr *rp = st->regs + r;

	if (rp->alias >= 0 && (uint32_t)rp->alias < st->nn) {
		*root = (uint32_t)rp->alias;
		*off += rp->alias_off;
		*space = 0;
	} else if (type_kind(type_repr(st->fn->reg_types[r])) == TK_PTR) {
		int64_t poff = 0;
		int32_t pr = pointee_root(st, r, &poff);

		if (pr >= 0 && (uint32_t)pr < st->nn) {
			*root = (uint32_t)pr;
			*off += poff;
			if (*space == 0) *space = 1;
		}
	}
	if (*space == 2 && *root < st->nn) *root = slice_canon_root(st, *root);
}

static int32_t defer_snapshot_ident (FnState *st, IRDefer *df, uint32_t k)
{
	if (df->var_reg >= st->nn) return -1;
	Repr *xr = st->regs + df->var_reg;

	if (df->cell_target) {
		uint32_t root;
		int64_t off;
		uint8_t space;

		defer_cell_loc(st, df, &root, &off, &space);
		int32_t at = find_cell(st, root, off, space);

		if (at >= 0) return (int32_t)st->cells[at].ident;
	} else {
		int32_t id = xr->prov >= 0 ? xr->prov : xr->derived;

		if (id < 0 && st->root_init[df->var_reg] >= 0)
			id = st->root_init[df->var_reg];
		if (id < 0 && xr->alias >= 0 && (uint32_t)xr->alias < st->nn)
			id = st->root_init[xr->alias];
		if (id >= 0) return id;
	}
	if (xr->dead) return -1;
	int32_t id = st->defer_id_at[k];

	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, df->var_reg);
		if (id < 0) return -1;
		st->d->idents[id].defer_only = 1;
		st->defer_id_at[k] = id;
	}
	xr->prov = id;
	defer_propagate_origin(st, df, id);
	return id;
}

static void defer_register_point (FnState *st, uint32_t slot, uint32_t k)
{
	IRDefer *df = st->ir->defers + st->defer_list[slot];

	if (df->smart) {
		if (df->cell_target) {
			uint32_t root;
			int64_t off;
			uint8_t space;

			defer_cell_loc(st, df, &root, &off, &space);
			int32_t at = find_cell(st, root, off, space);

			if (at >= 0) {
				st->cells[at].use_k = k;
				touch_ident(st, (int32_t)st->cells[at].ident, k);
			}
		} else if (df->var_reg < st->nn) touch_reg(st, df->var_reg, k);
	}
	st->snap_ident[slot] = df->smart ? defer_snapshot_ident(st, df, k) : -1;
	if (!st->summary) {
		df->snap_seen = 1;
		df->snap_id = (uint32_t)st->snap_ident[slot];
	}
	st->snap_gen[slot] = df->var_reg < st->nn ? st->root_gen[df->var_reg] : 0;
	if (!st->record && st->snap_done[slot]
			&& st->block_of && !st->bs[st->block_of[k]].in_final)
		return;
	memcpy(st->snap_regs[slot], st->regs, sizeof(Repr) * st->nn);
	memcpy(st->snap_use[slot], st->use_k, sizeof(uint32_t) * st->nn);
	memcpy(st->snap_roots[slot], st->root_init, sizeof(int32_t) * st->nn);
	memcpy(st->snap_cells[slot], st->cells, sizeof(Cell) * st->ncell);
	st->snap_ncell[slot] = st->ncell;
	st->snap_done[slot] = 1;
}

int32_t defer_snap_by_root (FnState *st, int32_t root)
{
	if (root < 0) return -1;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (df->smart && (int32_t)df->var_reg == root && st->snap_ident[s] >= 0)
			return st->snap_ident[s];
	}
	return -1;
}

int32_t defer_snap_by_reg (FnState *st, uint32_t reg)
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

static int defer_reg_is_value (FnState *st, IRDefer *df, int32_t snap, uint32_t reg)
{
	if (reg >= st->nn || st->regs[reg].dead || snap < 0) return 0;
	if (!type_ptr_compat(st->fn->reg_types[reg], df->var_type)) return 0;
	Repr *r = st->regs + reg;
	if (r->prov == snap || r->derived == snap) return 1;
	if (reg == df->var_reg && st->root_init[reg] == snap) return 1;
	return 0;
}

int32_t defer_return_snap (FnState *st, uint32_t reg)
{
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (df->smart && defer_reg_is_value(st, df, (int32_t)st->snap_ident[s], reg))
			return (int32_t)st->snap_ident[s];
	}
	return -1;
}

static uint32_t agg_root_reg (FnState *st, int32_t id, uint32_t reg)
{
	Ident *p = st->d->idents + id;

	if (p->root < st->nn && types[st->fn->reg_types[p->root]].size > 8) return p->root;
	return reg;
}

static void agg_prefer_cell (FnState *st, int32_t id, CellRef *cr)
{
	if (cr->cell) return;
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (types[st->fn->reg_types[c->root]].size > 8) {
			cr->reg = c->root;
			cr->cell = 1;
			cr->off = c->off;
			cr->space = c->space;
			return;
		}
	}
}

int defer_snap_id (FnState *st, int32_t id)
{
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (df->smart && st->snap_ident[s] == id) return 1;
	}
	return 0;
}

int defer_home_reg (FnState *st, uint32_t reg)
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

int defer_ident_redefined (FnState *st, int32_t id, uint32_t from, uint32_t extra)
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

void analyze_instr (FnState *st, uint32_t k)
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

int reg_live_out (FnState *st, uint32_t b, uint32_t r)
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

	for (uint32_t k = lo; k < lo + blk->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->src1 == root) return 1;
	}
	return 0;
}

int reach_use (FnState *st, uint32_t b, uint32_t skip, uint32_t root)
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

static int exit_ident_guard (FnState *st, uint32_t b, int32_t id, int force)
{
	if (st->d->idents[id].hoisted && st->d->idents[id].hoist_pred == b)
		return 1;
	if (cell_param_rooted(st, id)
			&& !(st->d->idents[id].owned
				&& st->d->idents[id].kind == IDENT_PARAM)) {
		destroy_mark_dead(st, id);
		if (!st->summary) st->d->idents[id].escaped = 1;
		return 1;
	}
	if (has_live_alias(st, id)) {
		return 1;
	}
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || !(rp->prov == id || rp->derived == id)) continue;
		if (reg_live_out(st, b, r)) {
			return 1;
		}
	}
	if (!force)
		for (uint32_t i = 0; i < st->ncell; i++)
			if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id
					&& reg_live_out(st, b, st->cells[i].root)) return 1;
	return 0;
}

static void exit_ident_pick (FnState *st, int32_t id, CellRef *cref, uint32_t *use)
{
	uint32_t best = 0;

	*use = 0;
	cref->reg = NO_REG;
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || !(rp->prov == id || rp->derived == id)) continue;
		if (st->use_k[r] > *use) *use = st->use_k[r];
		if (rp->prov == id && (cref->reg == NO_REG || st->use_k[r] >= best)) {
			best = st->use_k[r];
			cref->reg = r;
		}
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (c->use_k > *use) *use = c->use_k;
		if (cref->reg == NO_REG && c->use_k >= best) {
			best = c->use_k;
			cref->reg = c->root;
			cref->off = c->off;
			cref->cell = 1;
			cref->space = c->space;
		}
	}
	agg_prefer_cell(st, id, cref);
}

static int cell_container (FnState *st, Cell *c)
{
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == c->root && st->cells[i].space == 0)
			return (int32_t)st->cells[i].ident;
	return -1;
}

static uint32_t container_delay_use (FnState *st, int32_t id, uint32_t use)
{
	uint8_t cbefore = 0;
	uint32_t maxpoint = death_point_of(st, use, &cbefore);
	uint32_t maxuse = use;

	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;
		CellRef tc = { .reg = NO_REG };
		uint32_t euse = 0;
		uint8_t ebefore = 0;
		uint32_t epoint;

		if (c->dead || c->space == 0) continue;
		if (cell_container(st, c) != id) continue;
		exit_ident_pick(st, (int32_t)c->ident, &tc, &euse);
		if (!euse) continue;
		epoint = death_point_of(st, euse, &ebefore);
		if (epoint > maxpoint) {
			maxpoint = epoint;
			maxuse = euse;
		}
	}
	return maxuse;
}

static int32_t alias_top_id (FnState *st, int32_t id)
{
	for (int hop = 0; hop < 64 && id >= 0; hop++) {
		int32_t up = st->d->idents[id].alias_of;

		if (up < 0 || up == id) break;
		id = up;
	}
	return id;
}

static int alias_parent_defer (FnState *st, uint32_t b, uint32_t reg, int32_t id, uint32_t *use)
{
	int32_t top = alias_top_id(st, id);

	if (top == id) return 0;
	Ident *tp = st->d->idents + top;
	if (tp->root >= st->nn || st->root_init[tp->root] != top) return 0;
	uint32_t proot = tp->root;
	Ident *cur = st->d->idents + id;

	if (ident_destroy(tp)) {
		if (*use > st->use_k[proot]) st->use_k[proot] = *use;
		cur->dropped = 1;
		cur->exit_scheduled = 1;
		return 1;
	}
	if (!ident_destroy(cur)) {
		cur->dropped = 1;
		cur->exit_scheduled = 1;
		return 1;
	}
	if (st->block_of && b < st->block_n && reg_live_out(st, b, proot)) {
		cur->dropped = 1;
		cur->exit_scheduled = 1;
		return 1;
	}
	uint32_t top_use = st->use_k[proot];

	if (top_use > *use) *use = top_use;
	if (*use > st->use_k[reg]) st->use_k[reg] = *use;
	tp->dropped = 1;
	tp->exit_scheduled = 1;
	st->root_init[proot] = -1;
	return 0;
}

static int exit_ident_early (FnState *st, uint32_t b, int32_t id, int force)
{
	if (st->record && unused_own_param(st, id)) {
		destroy_mark_dead(st, id);
		return 1;
	}
	if (st->d->idents[id].owner_id >= 0) {
		destroy_mark_dead(st, id);
		return 1;
	}
	if (st->d->idents[id].in_container) {
		destroy_mark_dead(st, id);
		return 1;
	}
	return exit_ident_guard(st, b, id, force);
}

static void exit_ident (FnState *st, uint32_t b, int32_t id, int force)
{
	if (exit_ident_early(st, b, id, force)) return;
	CellRef cref = { .reg = NO_REG };

	uint32_t use;
	exit_ident_pick(st, id, &cref, &use);
	if (!cref.cell && cref.reg != NO_REG) cref.reg = agg_root_reg(st, id, cref.reg);
	if (!cref.cell && cref.reg != NO_REG
			&& defer_ident_redefined(st, id, st->bend, cref.reg))
		return;
	if (cref.reg != NO_REG)
		use = container_delay_use(st, id, use);
	if (cref.reg != NO_REG
			&& alias_parent_defer(st, b, cref.reg, id, &use)) {
		if (st->root_init[cref.reg] == id) st->root_init[cref.reg] = -1;
		destroy_mark_dead(st, id);
		return;
	}
	if (st->record || param_slot_of(st, cref.reg) < 0)
		destroy_mark_dead(st, id);
	if (cref.reg != NO_REG) {
		RowSpec rs = { .id = id, .reg = cref.reg, .cell = cref.cell,
				.off = cref.off, .point = use, .owns = 1, .space = cref.space,
				.force = st->d->idents[id].released
						&& st->pred_start[b + 1] - st->pred_start[b] <= 1 };

		st->d->idents[id].exit_scheduled = 1;
		exit_death(st, &rs);
	} else {
		st->d->idents[id].escaped = 1;
		st->d->idents[id].unproven = 1;
	}
}
static int reg_traces_to_param (FnState *st, uint32_t reg)
{
	uint32_t cur = reg;

	for (int hop = 0; hop < 8 && cur < st->nn; hop++) {
		Repr *r = st->regs + cur;

		if (cur != st->fn->sret && param_slot_of(st, cur) >= 0) return 1;
		if (r->alias >= 0 && (uint32_t)r->alias != cur) { cur = (uint32_t)r->alias; continue; }
		if (r->origin >= 0 && (uint32_t)r->origin != cur) { cur = (uint32_t)r->origin; continue; }
		if (r->load_root >= 0 && (uint32_t)r->load_root != cur) { cur = (uint32_t)r->load_root; continue; }
		break;
	}
	return 0;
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

static void exit_mark_borrowed (FnState *st, int32_t id)
{
	destroy_mark_dead(st, id);
	st->d->idents[id].escaped = 1;
	st->d->idents[id].returned = 1;
}

static void exit_reg_deaths (FnState *st, uint32_t b)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || rp->prov < 0 || reg_live_out(st, b, r)) continue;
		if (st->d->idents[rp->prov].owner_id >= 0) continue;
		if (reg_traces_to_param(st, r)
				&& !(st->d->idents[rp->prov].owned
					&& st->d->idents[rp->prov].kind == IDENT_PARAM)
				&& !defer_snap_id(st, rp->prov)) continue;
		if (field_manually_released(st, rp->prov)) {
			exit_mark_borrowed(st, rp->prov);
			continue;
		}
		exit_ident(st, b, rp->prov, 0);
	}
}

static void exit_cell_deaths (FnState *st, uint32_t b)
{
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || ident_cell_alive(st, b, (int32_t)c->ident)) continue;
		if (st->d->idents[c->ident].owner_id >= 0) continue;
		if ((c->param || reg_traces_to_param(st, c->root))
				&& !(st->d->idents[c->ident].owned
					&& st->d->idents[c->ident].kind == IDENT_PARAM)) continue;
		if (field_manually_released(st, (int32_t)c->ident)) {
			exit_mark_borrowed(st, (int32_t)c->ident);
			continue;
		}
		exit_ident(st, b, (int32_t)c->ident, 1);
	}
}

static void exit_dyn_deaths (FnState *st, uint32_t b)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		int32_t id = st->dyn_ids[r];

		if (id < 0 || st->dyn_state[r] != 1 || reg_live_out(st, b, r)) continue;
		Ident *p = st->d->idents + id;

		if (st->record && p->exit_scheduled) continue;
		if (st->record) p->exit_scheduled = 1;
		RowSpec rs = { .id = id, .reg = r, .owns = 1,
				.point = st->bend > st->bstart ? st->bend - 1 : st->bstart };

		exit_death(st, &rs);
	}
}

static void exit_deaths (FnState *st, uint32_t b)
{
	exit_reg_deaths(st, b);
	exit_cell_deaths(st, b);
	exit_dyn_deaths(st, b);
}

static int root_alias_live (FnState *st, uint32_t root)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead) continue;
		if (rp->alias == (int32_t)root) return 1;
		if (rp->load_root == (int32_t)root
				&& (rp->prov >= 0 || rp->derived >= 0
					|| type_is_aggregate(st->fn->reg_types[r])
					|| type_kind(st->fn->reg_types[r]) == TK_PTR))
			return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root) return 1;
	return 0;
}

static int ident_row_in_block (FnState *st, uint32_t b, int32_t id)
{
	uint32_t lo = st->cfg.blocks[b].start - st->start;
	uint32_t hi = lo + st->cfg.blocks[b].count;

	return pred_row_exists(st, id, lo, hi);
}

static int root_has_live_child (FnState *st, uint32_t r, int32_t id)
{
	for (int32_t j = first_alias_child(st, id); j >= 0; j = next_alias_child(st, j)) {
		Ident *c = st->d->idents + j;

		if (c->alias_of != id) continue;
		if (c->alias_gen != st->root_gen[r]) continue;
		if (!c->escaped && !c->dropped) return 1;
	}
	return 0;
}

static int root_copy_parent_live (FnState *st, uint32_t b, int32_t id)
{
	Ident *cur = st->d->idents + id;

	if (cur->alias_of < 0) return 0;
	Ident *par = st->d->idents + cur->alias_of;
	int par_live = has_holder(st, cur->alias_of)
			|| (par->root < st->nn && reg_live_out(st, b, par->root)
				&& st->root_init[par->root] == cur->alias_of);

	if (par_live) cur->dropped = 1;
	return par_live;
}

static int clear_dead_root_one (FnState *st, uint32_t b, uint32_t r)
{
	int32_t id = st->root_init[r];

	if (id < 0 || root_alias_live(st, r)) return 0;
	uint32_t init = st->block_of[st->d->idents[id].birth];
	if (reg_live_out(st, b, r) && reach_use(st, b, init, r)) return 0;
	if (defer_ident_redefined(st, id, st->bend, r)) return 0;
	if (root_has_live_child(st, r, id)) return 0;
	uint32_t use = st->use_k[r];
	if (alias_parent_defer(st, b, r, id, &use)) {
		st->root_init[r] = -1;
		return 1;
	}
	if (root_copy_parent_live(st, b, id)) {
		st->root_init[r] = -1;
		return 1;
	}
	if (!ident_row_in_block(st, b, id)) {
		RowSpec rs = { .id = id, .reg = r, .owns = 1, .point = use };
		exit_death(st, &rs);
		Ident *cur = st->d->idents + id;
		if (cur->alias_of >= 0 && cur->escaped) cur->dropped = 1;
	}
	st->root_init[r] = -1;
	return 1;
}

static void clear_dead_roots (FnState *st, uint32_t b)
{
	for (uint32_t pass = 0; pass < st->nn; pass++) {
		int changed = 0;

		for (uint32_t r = 0; r < st->nn; r++)
			changed |= clear_dead_root_one(st, b, r);
		if (!changed) return;
	}
}

void block_exit (FnState *st, uint32_t b)
{
	exit_deaths(st, b);
	for (uint32_t r = 0; r < st->nn; r++)
		if (!reg_live_out(st, b, r) && !defer_home_reg(st, r)
			&& (st->record || param_slot_of(st, r) < 0))
			repr_clear(st->regs + r);
	for (uint32_t i = st->ncell; i-- > 0;)
		if (st->cells[i].dead || !reg_live_out(st, b, st->cells[i].root)) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	clear_dead_roots(st, b);
	st->arg_n = 0;
}

static int root_alias_held_live_in (FnState *st, int32_t id, uint64_t *li)
{
	for (uint32_t q = 0; q < st->nn; q++) {
		Repr *rp = st->regs + q;

		if (!(li[q >> 6] & (1ull << (q & 63))) || rp->dead) continue;
		if (rp->alias >= 0 && (uint32_t)rp->alias < st->nn
				&& st->root_init[rp->alias] == id) return 1;
		if (rp->load_root >= 0 && (uint32_t)rp->load_root < st->nn
				&& st->root_init[rp->load_root] == id
				&& (rp->prov >= 0 || rp->derived >= 0
					|| type_is_aggregate(st->fn->reg_types[q])
					|| type_kind(st->fn->reg_types[q]) == TK_PTR))
			return 1;
	}
	return 0;
}

int holder_live_in (FnState *st, uint32_t b, int32_t id)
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
	return root_alias_held_live_in(st, id, li);
}

int pred_row_exists (FnState *st, int32_t id, uint32_t lo, uint32_t hi)
{
	if (lo < hi && lo < st->count) {
		uint32_t b = st->block_of[lo];
		uint32_t bs = st->cfg.blocks[b].start - st->start;

		if (bs == lo && bs + st->cfg.blocks[b].count == hi)
			return row_hash_has_block(st, b, id);
	}
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && (int32_t)in->ident == id
				&& in->point >= lo && in->point < hi)
			return 1;
	}
	return 0;
}

int defer_reg_dominates (FnState *st, IRDefer *df, uint32_t point, uint8_t before)
{
	if (!st->block_of || !st->block_n || df->body_start <= st->start) return 1;
	uint32_t reg_k = df->body_start - 1u - st->start;

	if (reg_k >= st->count) return 1;
	uint32_t reg_b = st->block_of[reg_k];
	uint32_t p = point < st->count ? point : st->count - 1;
	uint32_t death_b = st->block_of[p];

	if (reg_b == death_b) {
		if (point > reg_k) return 1;
		if (point == reg_k) return !before;
		return 0;
	}
	if (reg_b == 0) return 1;
	memset(st->seen, 0, st->block_n);
	uint32_t sp = 0;

	st->seen[0] = 1;
	st->stk[sp++] = 0;
	while (sp) {
		uint32_t x = st->stk[--sp];

		if (x == death_b) return 0;
		CfgBlock *blk = st->cfg.blocks + x;

		for (uint32_t i = 0; i < blk->succ_count; i++) {
			uint32_t s = blk->succ[i];

			if (s == reg_b || st->seen[s]) continue;
			st->seen[s] = 1;
			st->stk[sp++] = s;
		}
	}
	return 1;
}

int pred_row_covers (FnState *st, int32_t id, uint32_t lo, uint32_t hi)
{
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn != st->fidx || (int32_t)in->ident != id) continue;
		if (in->point < lo || in->point >= hi) continue;
		if (in->edge && in->point == hi - 1 && !in->before) continue;
		return 1;
	}
	return 0;
}

int edge_place_ok (FnState *st, uint32_t p, uint32_t b, uint8_t *before, uint32_t *point)
{
	CfgBlock *blk = st->cfg.blocks + p;
	uint32_t lo = blk->start - st->start;

	*before = 1;
	*point = lo + blk->count - 1;
	if (!blk->count) return 0;
	IRInstr *last = st->ir->instrs + blk->start + blk->count - 1;

	if (last->op == IR_JMP)
		return cfg_label_block(st->ir, &st->cfg, last->target) == b;
	if (last->op == IR_JZ || last->op == IR_JNZ) {
		if (st->cfg.blocks[b].start == blk->start + blk->count) {
			*before = 0;
			return 1;
		}
		if (cfg_label_block(st->ir, &st->cfg, last->target) != b) return 0;
		if (st->pred_start[b + 1] - st->pred_start[b] != 1) return 0;
		*point = st->cfg.blocks[b].start - st->start;
		*before = st->ir->instrs[st->start + *point].op == IR_LABEL ? 0 : 1;
		return 1;
	}
	if (last->op == IR_RET || last->op == IR_RETHI) return 0;
	return 1;
}

static int edge_place_rows (FnState *st, RowSpec *rs)
{
	uint32_t bc = st->d->insert_count;
	int added = 0;

	if (st->d->defer_mode != DESTROY_DEFER_ONLY && !plain_row_exists(st, rs))
		add_row(st, rs);
	int auto_row = st->d->insert_count > bc;

	if (auto_row) {
		st->d->inserts[bc].edge = 1;
		added++;
	}
	rs->edge = 1;
	if (add_defer_rows(st, rs, NULL)) added++;
	if (auto_row && rs->dropped) st->d->inserts[bc].skip_destroy = 1;
	return added;
}

static int edge_inserts_regs (FnState *st, BlockState *ps, uint32_t b, int32_t id, EdgePoint *pt)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	if (!ps->exit_regs) return -1;
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *er = ps->exit_regs + r;

		if (er->prov == id && !er->dead
				&& !(li[r >> 6] & (1ull << (r & 63)))) {
			uint32_t areg = agg_root_reg(st, id, r);

			if (defer_ident_redefined(st, id, pt->hi, r)) return 0;
			RowSpec rs = { .id = id, .reg = areg,
					.point = pt->point, .before = pt->before };

			return edge_place_rows(st, &rs);
		}
	}
	return -1;
}

static int edge_inserts_cells (FnState *st, BlockState *ps, uint32_t b, int32_t id, EdgePoint *pt)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t i = 0; i < ps->exit_ncell; i++) {
		Cell *c = ps->exit_cells + i;

		if (c->dead || (int32_t)c->ident != id
				|| param_slot_of(st, c->root) >= 0
				|| (li[c->root >> 6] & (1ull << (c->root & 63))))
			continue;
		if (!defer_ident_redefined(st, id, pt->hi, c->root)) {
			RowSpec rs = { .id = id, .reg = c->root, .cell = 1, .off = c->off,
					.point = pt->point, .before = pt->before, .space = c->space };

			return edge_place_rows(st, &rs);
		}
		return 0;
	}
	return -1;
}

static int edge_pred_reg_dead (BlockState *ps, uint32_t nn, int32_t id)
{
	if (!ps->exit_regs) return 0;
	for (uint32_t q = 0; q < nn; q++)
		if (ps->exit_regs[q].prov == id && ps->exit_regs[q].dead) return 1;
	return 0;
}

static int edge_inserts_root_pred (FnState *st, BlockState *ps, uint32_t b, int32_t id, EdgePoint *pt)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	if (!ps->out_root) return -1;
	for (uint32_t r = 0; r < st->nn; r++) {
		uint32_t areg;
		RowSpec rs;

		if (ps->out_root[r] != id) continue;
		if (edge_pred_reg_dead(ps, st->nn, id)) continue;
		if (li[r >> 6] & (1ull << (r & 63))) continue;
		if (defer_ident_redefined(st, id, pt->hi, r)) return 0;
		areg = agg_root_reg(st, id, r);
		rs = (RowSpec){ .id = id, .reg = areg,
				.point = pt->point, .before = pt->before };
		return edge_place_rows(st, &rs);
	}
	return -1;
}

static int edge_inserts (FnState *st, uint32_t b, int32_t id)
{
	int added = 0;

	if (st->d->idents[id].escaped && !st->d->idents[id].may_released) return 0;
	if (cell_param_rooted(st, id)) return 0;
	if (entry_row_exists(st, b, id)) return 0;
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		uint32_t lo = blk->start - st->start;
		uint32_t hi = lo + blk->count;
		BlockState *ps = st->bs + p;
		EdgePoint pt = { .hi = hi, .point = hi - 1, .before = 1 };
		int got;

		if (!blk->reachable || pred_row_covers(st, id, lo, hi)) continue;
		if (!edge_place_ok(st, p, b, &pt.before, &pt.point)) continue;
		got = edge_inserts_regs(st, ps, b, id, &pt);
		if (got >= 0) {
			added += got;
			continue;
		}
		got = edge_inserts_cells(st, ps, b, id, &pt);
		if (got >= 0) {
			added += got;
			continue;
		}
		got = edge_inserts_root_pred(st, ps, b, id, &pt);
		if (got >= 0) added += got;
	}
	return added;
}

static int edge_inserts_roots (FnState *st, uint32_t b, int32_t id)
{
	int added = 0;

	if (st->d->idents[id].escaped && !st->d->idents[id].may_released) return 0;
	if (cell_param_rooted(st, id) || entry_row_exists(st, b, id)) return 0;
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		uint32_t lo = blk->start - st->start;
		uint32_t hi = lo + blk->count;
		EdgePoint pt = { .hi = hi, .point = hi - 1, .before = 1 };
		int got;

		if (!blk->reachable || pred_row_covers(st, id, lo, hi)) continue;
		if (!edge_place_ok(st, p, b, &pt.before, &pt.point)) continue;
		got = edge_inserts_root_pred(st, st->bs + p, b, id, &pt);
		if (got >= 0) added += got;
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
		if (!er) continue;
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

	if (!er) return 1;
	for (uint32_t r = 0; r < st->nn; r++)
		if (!er[r].dead && (er[r].prov == id || er[r].derived == id)) alive = 1;
	for (uint32_t r = 0; r < st->nn; r++)
		if ((st->bs + p)->out_root[r] == id) alive = 1;
	if (!alive || pred_row_exists(st, id, lo, hi)) return 1;
	if (!depth || st->pred_start[p + 1] == st->pred_start[p]) return 0;
	for (uint32_t pi = st->pred_start[p]; pi < st->pred_start[p + 1]; pi++)
		if (!pred_covered_rec(st, st->preds[pi], id, depth - 1)) return 0;
	return 1;
}

static int purge_keep_defer (FnState *st, Insertion *in, int32_t id)
{
	if (in->defer == NO_DEFER) return 0;
	if (in->sticky) return 1;
	return st->d->idents[id].released || st->d->idents[id].escaped;
}

static void entry_edge_purge_preds (FnState *st, uint32_t b, int32_t id)
{
	uint32_t j = 0;

	for (uint32_t i = 0; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && (int32_t)in->ident == id && in->point < st->count
				&& pred_block(st, b, st->block_of[in->point])
				&& !purge_keep_defer(st, in, id))
			continue;
		st->d->inserts[j++] = *in;
	}
	st->d->insert_count = j;
	st->row_hash_dirty = 1;
}

static int entry_edge_fallback (FnState *st, uint32_t b, int32_t id)
{
	int added = edge_inserts(st, b, id);

	if (!added) added = edge_inserts_roots(st, b, id);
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
	entry_edge_purge_preds(st, b, id);
	return 0;
}

static int entry_fallback_done (FnState *st, uint32_t b, RowSpec *dth)
{
	if (!dth->cell && (st->regs[dth->reg].may_dead
			|| st->d->idents[dth->id].may_released)
			&& !st->d->idents[dth->id].hoisted) {
		if (entry_edge_fallback(st, b, dth->id)) return 1;
	}
	if (st->d->idents[dth->id].exit_scheduled
			&& !st->d->idents[dth->id].hoisted) {
		if (entry_edge_fallback(st, b, dth->id)) return 1;
	}
	return 0;
}

static void entry_ident_insert (FnState *st, uint32_t b, RowSpec *dth)
{
	if (!st->record) return;
	if (dth->reg == NO_REG) {
		if (!edge_inserts(st, b, dth->id)) {
			st->d->idents[dth->id].escaped = 1;
			st->d->idents[dth->id].unproven = 1;
		}
		return;
	}
	if (entry_fallback_done(st, b, dth)) return;
	if (st->cfg.blocks[b].succ_count == 1
			&& entry_row_exists(st, st->cfg.blocks[b].succ[0], dth->id))
		return;
	uint32_t bstart = st->cfg.blocks[b].start - st->start;
	uint8_t ebefore = st->ir->instrs[st->start + bstart].op == IR_LABEL ? 0 : 1;
	uint32_t bc = st->d->insert_count;
	RowSpec rs = { .id = dth->id, .reg = dth->reg, .cell = dth->cell,
			.off = dth->off, .point = bstart, .before = ebefore };
	rs.space = dth->space;
	int blocked = 0;

	add_defer_rows(st, &rs, &blocked);
	if (st->d->insert_count > bc) st->d->idents[dth->id].unproven = 0;
	if (blocked || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	if (st->d->idents[dth->id].in_container) return;
	uint32_t ac = st->d->insert_count;

	if (!plain_row_exists(st, &rs)) add_row(st, &rs);
	if (rs.dropped && st->d->insert_count > ac)
		st->d->inserts[st->d->insert_count - 1].skip_destroy = 1;
	if (st->d->insert_count > bc && !st->d->idents[dth->id].escaped)
		st->d->idents[dth->id].unproven = 0;
}


static int entry_ident_guard (FnState *st, uint32_t b, int32_t id)
{
	if (id >= 0 && st->d->idents[id].owner_id >= 0) return 1;
	if (id >= 0 && st->d->idents[id].dropped
			&& st->d->idents[id].alias_of >= 0) return 1;
	if (holder_live_in(st, b, id)) return 1;
	if (has_live_alias(st, id)) return 1;
	if (cell_param_rooted(st, id)) {
		destroy_mark_dead(st, id);
		if (!st->summary) {
			st->d->idents[id].escaped = 1;
			st->d->idents[id].returned = 1;
		}
		return 1;
	}
	if (field_manually_released(st, id)) {
		destroy_mark_dead(st, id);
		if (!st->summary) {
			st->d->idents[id].escaped = 1;
			st->d->idents[id].returned = 1;
		}
		return 1;
	}
	return 0;
}

static void entry_ident_pick (FnState *st, int32_t id, CellRef *cref)
{
	uint32_t best = 0;

	cref->reg = NO_REG;
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if ((rp->dead && !rp->may_dead) || rp->prov != id) continue;
		if (cref->reg == NO_REG || st->use_k[r] >= best) {
			best = st->use_k[r];
			cref->reg = r;
		}
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (int32_t)c->ident != id) continue;
		if (cref->reg == NO_REG && c->use_k >= best) {
			best = c->use_k;
			cref->reg = c->root;
			cref->off = c->off;
			cref->cell = 1;
			cref->space = c->space;
		}
	}
	agg_prefer_cell(st, id, cref);
}

static void entry_ident (FnState *st, uint32_t b, int32_t id)
{
	if (entry_ident_guard(st, b, id)) return;
	CellRef cref = { .reg = NO_REG };

	entry_ident_pick(st, id, &cref);
	if (!cref.cell && cref.reg != NO_REG)
		cref.reg = agg_root_reg(st, id, cref.reg);
	if (st->record || param_slot_of(st, cref.reg) < 0)
		destroy_mark_dead(st, id);
	RowSpec dth = { .id = id, .reg = cref.reg, .off = cref.off,
			.cell = cref.cell, .space = cref.space };

	entry_ident_insert(st, b, &dth);
}

static void entry_ident_root (FnState *st, uint32_t b, int32_t id, uint32_t r)
{
	CellRef cref = { .reg = r };

	if (entry_ident_guard(st, b, id)) return;
	cref.reg = agg_root_reg(st, id, cref.reg);
	if (st->record || param_slot_of(st, cref.reg) < 0)
		destroy_mark_dead(st, id);
	st->regs[cref.reg].may_dead = 1;
	RowSpec dth = (RowSpec){ .id = id, .reg = cref.reg, .off = cref.off,
			.cell = cref.cell, .space = cref.space };

	entry_ident_insert(st, b, &dth);
}

static int entry_has_live_holder (FnState *st, int32_t id, uint64_t *li)
{
	if (root_alias_held_live_in(st, id, li)) return 1;
	for (uint32_t q = 0; q < st->nn; q++)
		if ((st->regs[q].prov == id || st->regs[q].derived == id)
				&& !(st->regs[q].dead && !st->regs[q].may_dead)
				&& !(li[q >> 6] & (1ull << (q & 63))))
			return 1;
	for (uint32_t q = 0; q < st->ncell; q++) {
		Cell *c = st->cells + q;

		if ((int32_t)c->ident == id && !c->dead
				&& !(li[c->root >> 6] & (1ull << (c->root & 63))))
			return 1;
	}
	return 0;
}

static void entry_deaths_roots (FnState *st, uint32_t b, uint64_t *li)
{
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		BlockState *ps = st->bs + st->preds[pi];
		uint32_t rel = st->cfg.blocks[b].start - st->start;

		if (!st->cfg.blocks[st->preds[pi]].reachable) continue;
		if (!ps->out_root) continue;
		for (uint32_t r = 0; r < st->nn; r++) {
			int32_t id = ps->out_root[r];

			if (id < 0 || (li[r >> 6] & (1ull << (r & 63)))) continue;
			if (root_live_merge(st, b, r)) continue;
			if (st->d->idents[id].dropped
					|| (st->d->idents[id].released
						&& !st->d->idents[id].may_released)) continue;
			if (row_hash_has_block(st, b, id)) continue;
			if (entry_has_live_holder(st, id, li)) continue;
			if (defer_ident_redefined(st, id, rel, r)) continue;
			entry_ident_root(st, b, id, r);
		}
	}
}

void entry_deaths (FnState *st, uint32_t b)
{
	uint64_t *li = st->cfg.blocks[b].live_in;
	uint32_t rel = st->cfg.blocks[b].start - st->start;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if ((rp->dead && !rp->may_dead) || rp->prov < 0
				|| (li[r >> 6] & (1ull << (r & 63))))
			continue;
		if (defer_ident_redefined(st, rp->prov, rel, r)) continue;
		entry_ident(st, b, rp->prov);
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || (li[c->root >> 6] & (1ull << (c->root & 63)))) continue;
		entry_ident(st, b, (int32_t)c->ident);
	}
	entry_deaths_roots(st, b, li);
}

