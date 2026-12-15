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
	defer_propagate_origin(st, df, id);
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
	if (type_repr(st->fn->reg_types[reg]) != type_repr(df->var_type)) return 0;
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

	for (uint32_t k = lo; k < lo + blk->count; k++)
		if (st->ir->instrs[st->start + k].src1 == root) return 1;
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
	if (cell_param_rooted(st, id)) {
		destroy_mark_dead(st, id);
		if (!st->summary) st->d->idents[id].escaped = 1;
		return 1;
	}
	if (has_live_alias(st, id)) return 1;
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead || !(rp->prov == id || rp->derived == id)) continue;
		if (reg_live_out(st, b, r)) return 1;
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

static void exit_ident (FnState *st, uint32_t b, int32_t id, int force)
{
	if (exit_ident_guard(st, b, id, force)) return;
	uint32_t use;
	CellRef cref = { .reg = NO_REG };

	exit_ident_pick(st, id, &cref, &use);
	if (!cref.cell && cref.reg != NO_REG) cref.reg = agg_root_reg(st, id, cref.reg);
	if (!cref.cell && cref.reg != NO_REG
			&& defer_ident_redefined(st, id, st->bend, cref.reg))
		return;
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
			destroy_mark_dead(st, rp->prov);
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
			destroy_mark_dead(st, (int32_t)c->ident);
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
		RowSpec rs = { .id = id, .reg = r, .owns = 1,
				.point = st->bend > st->bstart ? st->bend - 1 : st->bstart };

		exit_death(st, &rs);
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

static int ident_row_in_block (FnState *st, uint32_t b, int32_t id)
{
	uint32_t lo = st->cfg.blocks[b].start - st->start;
	uint32_t hi = lo + st->cfg.blocks[b].count;

	return pred_row_exists(st, id, lo, hi);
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
					&& st->d->idents[j].alias_gen == st->root_gen[r]
					&& !st->d->idents[j].escaped) {
				Ident *cur = st->d->idents + st->root_init[r];

				if (cur->alias_of >= 0 && cur->escaped)
					cur->dropped = 1;
				st->root_init[r] = -1;
				break;
			}
		if (st->root_init[r] < 0) continue;
		if (!ident_row_in_block(st, b, st->root_init[r])) {
			RowSpec rs = { .id = st->root_init[r], .reg = r, .owns = 1,
					.point = st->use_k[r] };
			Ident *cur = st->d->idents + st->root_init[r];

			exit_death(st, &rs);
			if (cur->alias_of >= 0 && cur->escaped)
				cur->dropped = 1;
		}
		st->root_init[r] = -1;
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
	return 0;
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

int edge_place_ok (FnState *st, uint32_t p, uint32_t b, uint8_t *before)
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

static int edge_place_rows (FnState *st, RowSpec *rs)
{
	uint32_t bc = st->d->insert_count;
	int added = 0;

	if (st->d->defer_mode != DESTROY_DEFER_ONLY)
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

static int edge_inserts_regs (FnState *st, BlockState *ps, uint32_t b,
		int32_t id, uint32_t hi)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *er = ps->exit_regs + r;

		if (er->prov == id && !er->dead
				&& !(li[r >> 6] & (1ull << (r & 63)))) {
			uint32_t areg = agg_root_reg(st, id, r);

			if (!defer_ident_redefined(st, id, hi, r)) {
				RowSpec rs = { .id = id, .reg = areg, .point = hi - 1, .before = 1 };

				return edge_place_rows(st, &rs);
			}
			return 0;
		}
	}
	return -1;
}

static int edge_inserts_cells (FnState *st, BlockState *ps, uint32_t b,
		int32_t id, uint32_t hi)
{
	uint64_t *li = st->cfg.blocks[b].live_in;

	for (uint32_t i = 0; i < ps->exit_ncell; i++) {
		Cell *c = ps->exit_cells + i;

		if (c->dead || (int32_t)c->ident != id
				|| param_slot_of(st, c->root) >= 0
				|| (li[c->root >> 6] & (1ull << (c->root & 63))))
			continue;
		if (!defer_ident_redefined(st, id, hi, c->root)) {
			RowSpec rs = { .id = id, .reg = c->root, .cell = 1, .off = c->off,
					.point = hi - 1, .before = 1, .space = c->space };

			return edge_place_rows(st, &rs);
		}
		return 0;
	}
	return -1;
}

static int edge_inserts (FnState *st, uint32_t b, int32_t id)
{
	int added = 0;

	if (cell_param_rooted(st, id)) return 0;
	if (entry_row_exists(st, b, id)) return 0;
	for (uint32_t pi = st->pred_start[b]; pi < st->pred_start[b + 1]; pi++) {
		uint32_t p = st->preds[pi];
		CfgBlock *blk = st->cfg.blocks + p;
		uint32_t lo = blk->start - st->start;
		uint32_t hi = lo + blk->count;
		BlockState *ps = st->bs + p;
		int got;

		if (!blk->reachable || blk->succ_count != 1 || blk->succ[0] != b
				|| pred_row_exists(st, id, lo, hi)) continue;
		got = edge_inserts_regs(st, ps, b, id, hi);
		if (got >= 0) {
			added += got;
			continue;
		}
		got = edge_inserts_cells(st, ps, b, id, hi);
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
	if (!depth || st->pred_start[p + 1] == st->pred_start[p]) return 0;
	for (uint32_t pi = st->pred_start[p]; pi < st->pred_start[p + 1]; pi++)
		if (!pred_covered_rec(st, st->preds[pi], id, depth - 1)) return 0;
	return 1;
}

static int purge_keep_defer (FnState *st, Insertion *in, int32_t id)
{
	if (in->defer == NO_DEFER) return 0;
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
	if (!dth->cell && st->regs[dth->reg].may_dead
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

	add_row(st, &rs);
	if (rs.dropped && st->d->insert_count > ac)
		st->d->inserts[st->d->insert_count - 1].skip_destroy = 1;
	if (st->d->insert_count > bc && !st->d->idents[dth->id].escaped)
		st->d->idents[dth->id].unproven = 0;
}


static int entry_ident_guard (FnState *st, uint32_t b, int32_t id)
{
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

void entry_deaths (FnState *st, uint32_t b)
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

