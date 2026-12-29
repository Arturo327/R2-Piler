#include "destroy/analysis.h"
static int32_t addr_base (FnState *st, uint32_t reg, int64_t *off)
{
	uint32_t cur = reg;

	*off = 0;
	for (int hop = 0; hop < 8 && cur < st->nn; hop++) {
		Repr *r = st->regs + cur;

		if (r->load_root >= 0) {
			*off = r->load_off;
			return r->load_root;
		}
		if (r->alias >= 0) {
			*off = r->alias_off;
			return r->alias;
		}
		if (r->origin >= 0 && (uint32_t)r->origin != cur) {
			cur = (uint32_t)r->origin;
			continue;
		}
		if (type_kind(st->fn->reg_types[cur]) == TK_PTR) return (int32_t)cur;
		if (is_cell_root(st, cur)) return (int32_t)cur;
		break;
	}
	return -1;
}

static void handle_add_sub_tail (FnState *st, IRInstr *in, Repr *d, int32_t prov, int32_t alias)
{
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
	} else if (in->src2 < st->nn && st->regs[in->src2].is_const) {
		int64_t boff = 0;
		int32_t base = addr_base(st, in->src1, &boff);

		if (base >= 0) {
			int64_t delta = st->regs[in->src2].const_val;

			d->load_root = base;
			d->load_off = boff + (in->op == IR_ADD ? delta : -delta);
		}
	}
}

void handle_add_sub (FnState *st, IRInstr *in, uint32_t k)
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
	handle_add_sub_tail(st, in, d, prov, alias);
}
/* Cell root resolution shared by loads (write == 0) and stores (write == 1).
   Precedence: 1. direct local root; 2. tracked alias (loads exclude
   ALIAS_SRET), whose slice load_root redirects to space 2; 3. cell-root
   register; 4. pointee root (space 1). Stores flag local=1 on 1-2. */
uint32_t slice_canon_root (FnState *st, uint32_t root)
{
	int32_t at = find_cell(st, root, 0, 0);

	if (at < 0) return root;
	uint32_t id = st->cells[at].ident;

	if (id >= st->d->ident_count) return root;
	int32_t dr = st->d->idents[id].desc_root;

	if (dr >= 0 && (uint32_t)dr < st->nn) return (uint32_t)dr;
	return root;
}

void resolve_cell_root (FnState *st, IRInstr *in, CellRef *c, int write)
{
	int direct = write ? in->op == IR_STR_LOCAL : in->op == IR_LD_LOCAL;

	if (direct && in->src1 < st->nn) {
		c->root = in->src1;
		c->local = write;
	} else if (in->src1 < st->nn && st->regs[in->src1].alias != -1
			&& (write || st->regs[in->src1].alias != ALIAS_SRET)) {
		c->root = (uint32_t)st->regs[in->src1].alias;
		c->off += st->regs[in->src1].alias_off;
		c->local = write;
		if (!write && st->regs[c->root].load_root >= 0
				&& type_kind(st->fn->reg_types[st->regs[c->root].load_root]) == TK_SLICE) {
			c->root = (uint32_t)st->regs[c->root].load_root;
			c->space = 2;
			c->root = slice_canon_root(st, c->root);
		} else if (write && st->regs[in->src1].load_root >= 0) {
			c->root = (uint32_t)st->regs[in->src1].load_root;
			c->space = 2;
			c->root = slice_canon_root(st, c->root);
		}
	} else if (in->src1 < st->nn && is_cell_root(st, in->src1)) {
		c->root = in->src1;
	} else if (in->src1 < st->nn) {
		int64_t poff = 0;
		int32_t proot = pointee_root(st, in->src1, &poff);

		if (proot >= 0) {
			c->root = (uint32_t)proot;
			c->off += poff;
			c->space = reg_agg_addr(st, c->root) ? 0 : 1;
		}
	}
}

static void slice_touch_siblings (FnState *st, int32_t root, uint32_t k)
{
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->dead || c->space != 2 || (int32_t)c->root != root) continue;
		c->use_k = k;
		touch_ident(st, (int32_t)c->ident, k);
	}
}

static void load_apply_cell (FnState *st, IRInstr *in, CellRef *c, int32_t at, uint32_t k)
{
	TypeKind dk = type_kind(type_repr(st->fn->reg_types[in->dst]));

	st->cells[at].use_k = k;
	if (st->fn->reg_types[in->dst] == st->fn->reg_types[c->root]
			|| dk == TK_PTR || dk == TK_CLASS || dk == TK_SLICE
			|| (c->space != 0 && dk == TK_STRUCT))
		st->regs[in->dst].prov = (int32_t)st->cells[at].ident;
	st->regs[in->dst].load_root = (int32_t)c->root;
	st->regs[in->dst].load_off = c->off;
	touch_ident(st, (int32_t)st->cells[at].ident, k);
	if (c->space == 2) slice_touch_siblings(st, (int32_t)c->root, k);
}

static int load_is_vptr (FnState *st, uint32_t root, int64_t off, TypeId t)
{
	TypeId cls = type_canon(st->fn->reg_types[root]);
	TypeId rt = type_repr(t);

	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	if (!types[cls].has_vtable || off < 0 || off % 8) return 0;
	if ((uint64_t)off == type_vptr_offset(cls))
		return (type_kind(rt) == TK_PTR && types[rt].base == TYPE_VOID)
			|| type_kind(rt) == TK_FN
			|| (type_kind(rt) == TK_PTR && type_kind(types[rt].base) == TK_FN);
	if ((uint32_t)(off / 8) > types[cls].vtable_count) return 0;
	return type_kind(rt) == TK_FN
		|| (type_kind(rt) == TK_PTR && type_kind(types[rt].base) == TK_FN);
}

static int load_no_cell (FnState *st, IRInstr *in, CellRef *c, uint32_t k)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;

	if (space == 1 && in->dst < st->nn
			&& param_pointee_lazy(st, (uint32_t)root, off, in->dst, k))
		return 1;
	if (space == 1 && in->dst < st->nn) {
		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
	}
	if (st->root_init[root] >= 0 && in->dst < st->nn
			&& type_kind(st->fn->reg_types[root]) == TK_CLASS) {
		TypeId t = st->fn->reg_types[in->dst];

		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
		if ((type_kind(t) == TK_PTR || type_is_aggregate(t))
				&& !load_is_vptr(st, (uint32_t)root, off, t)
				&& !destroy_releases_field(st, st->fn->reg_types[root], off))
			st->d->idents[st->root_init[root]].escaped = 1;
	} else if (in->dst < st->nn && (type_is_aggregate(st->fn->reg_types[root])
			|| reg_agg_addr(st, root))) {
		st->regs[in->dst].load_root = root;
		st->regs[in->dst].load_off = off;
	}
	return 0;
}

void handle_load (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	kill_reg(st, in->dst, k);
	if (in->src1 < st->nn && in->dst < st->nn) {
		Repr *sr = st->regs + in->src1;

		if (sr->prov >= 0 && st->d->idents[sr->prov].pointee_owned)
			st->regs[in->dst].derived = sr->prov;
	}
	CellRef c = { .root = NO_REG, .off = in->imm64 };

	resolve_cell_root(st, in, &c, 0);
	if ((int32_t)c.root < 0) return;
	touch_root(st, c.root, k);
	if (in->dst < st->nn && type_repr(st->fn->reg_types[c.root]) == TYPE_ANY)
		st->regs[in->dst].cast_loss = 1;
	int32_t at = find_cell(st, c.root, c.off, c.space);

	if (at >= 0 && in->dst < st->nn)
		load_apply_cell(st, in, &c, at, k);
	else if (at < 0)
		load_no_cell(st, in, &c, k);
}

static int class_copy_reuse (FnState *st, int32_t root, uint32_t k, int32_t id)
{
	int32_t cid = k < st->count ? st->root_site[k] : -1;

	if (cid < 0 || st->d->idents[cid].alias_of != id)
		return 0;
	st->root_ids[root] = cid;
	st->root_init[root] = cid;
	st->d->idents[cid].escaped = 0;
	st->d->idents[cid].dropped = 0;
	st->regs[root].prov = cid;
	touch_ident(st, cid, k);
	return 1;
}

static void class_copy_install (FnState *st, int32_t srcroot, int32_t src_id, CellRef *cell)
{
	uint32_t root = cell->root;

	if (cell->k < st->count) st->root_site[cell->k] = cell->id;
	st->root_ids[root] = cell->id;
	Ident *cp = st->d->idents + cell->id;
	Ident *sp = st->d->idents + src_id;

	set_alias_of(st, cell->id, src_id);
	cp->alias_gen = st->root_gen[srcroot];
	cp->destroy_sym = construct_sym(st->d, st->fn->reg_types[root], sp->destroy_sym);
	cp->inited = 1;
	cp->dropped = 0;
	cp->escaped = 0;
	cp->released = 0;
	cp->returned = 0;
	cp->unproven = 0;
	cp->may_released = 0;
	cp->exit_scheduled = 0;
	st->root_init[root] = cell->id;
	put_cell(st, cell);
	st->regs[root].prov = cell->id;
	touch_ident(st, cell->id, cell->k);
}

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
	if (class_copy_reuse(st, root, k, id)) return 1;
	int32_t best = -1;

	for (int32_t j = first_alias_child(st, id); j >= 0; j = next_alias_child(st, j)) {
		Ident *c = st->d->idents + j;

		if (c->alias_of == id && c->kind == IDENT_STACK
				&& !c->dropped && !c->exit_scheduled
				&& c->root < st->nn && st->root_init[c->root] == j
				&& (best < 0 || j < best))
			best = j;
	}
	if (best >= 0) id = best;
	
	int32_t cur = st->root_ids[root];

	if (cur >= 0 && st->d->idents[cur].alias_of < 0 && st->root_init[root] == cur
			&& !st->record)
		return 0;
	int32_t cid = new_ident(st, IDENT_STACK, k, (uint32_t)root);

	if (cid < 0) return 0;
	CellRef cell = { .root = (uint32_t)root, .off = 0, .id = cid, .k = k };

	class_copy_install(st, srcroot, id, &cell);
	return 1;
}

int repr_is_null (Repr *r, Repr *all, uint32_t nn)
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
	if (base < 0 || (uint32_t)base >= st->nn) return 0;
	TypeId t = st->fn->reg_types[base];

	if (type_kind(t) != TK_ARRAY) return 0;
	TypeId elem = type_repr(types[t].base);

	return type_kind(elem) == TK_PTR;
}

int dyn_mark (FnState *st, int32_t root, int32_t id, uint32_t k)
{
	int32_t base = dyn_base(st, root);

	if (!dyn_elem_ptr(st, base)) return 0;
	Ident *v = st->d->idents + id;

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

static int dyn_elem_class (FnState *st, int32_t base)
{
	if (base < 0 || (uint32_t)base >= st->nn) return 0;
	if (type_kind(type_repr(st->fn->reg_types[base])) != TK_ARRAY) return 0;
	TypeId leaf = type_repr(type_flat_element(st->fn->reg_types[base]));

	return type_kind(leaf) == TK_CLASS
		&& class_destroy_sym(st->d, leaf) != NO_SYMBOL;
}

static uint32_t dyn_leaf_count (TypeId t)
{
	uint32_t n = 1;

	while (type_kind(t) == TK_ARRAY) {
		n *= types[t].count ? types[t].count : 1;
		t = types[t].base;
	}
	return n;
}

static void warn_dyn_class_overwrite (FnState *st, int32_t root, uint32_t k)
{
	if (st->summary || k >= st->count) return;
	IRInstr *in = st->ir->instrs + st->start + k;
	uint16_t line = in->line ? in->line : 1;
	uint16_t col = in->col ? in->col : 1;
	uint16_t len = 0;
	const char *name = local_name(st, (uint32_t)root, &len);

	if (name)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, len },
				"'%.*s' is overwritten through a dynamic index; the"
				" previous class element is not destroyed automatically;"
				" destroy it explicitly before overwriting",
				(int)len, name);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"class array is overwritten through a dynamic index; the"
				" previous class element is not destroyed automatically;"
				" destroy it explicitly before overwriting");
}

static int dyn_class_container (FnState *st, int32_t root, Ident *v, uint32_t k)
{
	if (!st->elem_any || (uint32_t)root >= st->nn) return 0;
	uint32_t leaves = dyn_leaf_count(type_repr(st->fn->reg_types[root]));

	for (uint32_t i = 0; i < leaves; i++) {
		int32_t eid = slotmap_get(&st->elem_ids, (uint32_t)root, i);

		if (eid < 0 || !st->d->idents[eid].inited) return 0;
	}
	int32_t cid = new_ident(st, IDENT_STACK, k, (uint32_t)root);
	if (cid < 0) return 0;
	st->dyn_ids[root] = cid;
	st->dyn_state[root] = 1;
	st->d->idents[cid].container = 1;
	st->d->idents[cid].owned = 1;
	st->d->idents[cid].inited = 1;
	st->d->idents[cid].destroy_sym = v->destroy_sym;
	st->d->idents[cid].cell_type =
		type_flat_element(st->fn->reg_types[root]);
	warn_dyn_class_overwrite(st, root, k);
	return 1;
}

int dyn_mark_class (FnState *st, int32_t root, int32_t tid, uint32_t k)
{
	Ident *v = st->d->idents + tid;

	if (!dyn_elem_class(st, root)) return 0;
	if (!v->inited || v->destroy_sym == NO_SYMBOL) return 0;
	if (st->dyn_state[root] == 2) return 0;
	if (st->dyn_state[root] == 1) {
		Ident *c = st->d->idents + st->dyn_ids[root];

		if (c->destroy_sym != v->destroy_sym) {
			st->dyn_state[root] = 2;
			return 0;
		}
	} else if (!dyn_class_container(st, root, v, k)) return 0;
	v->returned = 1;
	v->in_container = 1;
	touch_ident(st, st->dyn_ids[root], k);
	return 1;
}

void dyn_taint (FnState *st, int32_t root)
{
	int32_t base = dyn_base(st, root);

	if (dyn_elem_ptr(st, base) || dyn_elem_class(st, base))
		st->dyn_state[base] = 2;
}

static int32_t traced_param_slot (FnState *st, uint32_t reg)
{
	uint32_t cur = reg;

	for (int hop = 0; hop < 8 && cur < st->nn; hop++) {
		Repr *r = st->regs + cur;

		if (cur != st->fn->sret && param_slot_of(st, cur) >= 0)
			return param_slot_of(st, cur);
		if (r->alias >= 0 && (uint32_t)r->alias != cur) { cur = (uint32_t)r->alias; continue; }
		if (r->origin >= 0 && (uint32_t)r->origin != cur) { cur = (uint32_t)r->origin; continue; }
		if (r->load_root >= 0 && (uint32_t)r->load_root != cur) { cur = (uint32_t)r->load_root; continue; }
		break;
	}
	return -1;
}

static int param_owns_pointee (FnState *st, uint32_t slot)
{
	if (st->fn->param_cell && slot < st->fn->param_count
			&& st->fn->param_cell[slot] == 2)
		return 1;
	if (st->summary && slot < st->param_n && st->param_regs[slot] < st->nn) {
		int32_t rid = st->root_init[st->param_regs[slot]];

		if (rid >= 0 && (uint32_t)rid < st->d->ident_count
				&& st->d->idents[rid].pointee_owned)
			return 1;
	}
	return 0;
}

static int handle_store_space (FnState *st, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint32_t k = c->k;
	int32_t id = c->id;
	uint8_t space = c->space;

	if (space == 2 && root >= 0) {
		int32_t sroot = c->reg < st->nn ? st->regs[c->reg].load_root : -1;
		int32_t oldat = find_cell(st, (uint32_t)root, off, 2);

		if (oldat >= 0 && sroot >= 0 && (uint32_t)sroot < st->nn
				&& st->root_init[sroot] == (int32_t)st->cells[oldat].ident)
			st->root_init[sroot] = -1;
		kill_cell(st, (uint32_t)root, off, k, 2);
		put_cell(st, &(CellRef){ .root = (uint32_t)root, .off = off, .id = id, .k = k, .space = 2 });
		touch_ident(st, id, k);
		return 1;
	}
	if (space == 1 && root >= 0 && dyn_mark(st, root, id, k)) return 1;
	if (space == 1 && root >= 0) {
		int32_t slot = traced_param_slot(st, (uint32_t)root);

		kill_cell(st, (uint32_t)root, off, k, 1);
		put_cell(st, &(CellRef){ .root = (uint32_t)root, .off = off, .id = id, .k = k, .space = 1 });
		if (slot >= 0) st->d->idents[id].returned = 1;
		if (st->summary) track_param_pointee(st, slot, id);
		if (slot >= 0 && !param_owns_pointee(st, (uint32_t)slot))
			st->d->idents[id].escaped = 1;
		touch_ident(st, id, k);
		return 1;
	}
	return 0;
}

static void move_slice_elem_cells (FnState *st, int32_t oldroot,
		int32_t root, uint32_t k)
{
	if (oldroot < 0 || root < 0 || oldroot == root) return;
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *cell = st->cells + i;

		if (cell->dead || cell->space != 2
				|| (int32_t)cell->root != oldroot) continue;
		cell->root = (uint32_t)root;
		cell->use_k = k;
		touch_ident(st, (int32_t)cell->ident, k);
	}
}

static int handle_store_local (FnState *st, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint32_t k = c->k;
	int32_t id = c->id;
	int local = c->local;
	uint8_t space = c->space;
	uint32_t src = c->reg;

	if (off == 0 && class_copy_child(st, root, src, k, id)) return 1;
	if (root >= 0 && off == 0 && cell_space(st, (uint32_t)root, local)) {
		if (type_kind(st->fn->reg_types[root]) == TK_SLICE
				&& src < st->nn && st->regs[src].load_root >= 0) {
			int32_t oroot = st->regs[src].load_root;

			if (find_cell(st, (uint32_t)oroot, 0, 0) < 0)
				move_slice_elem_cells(st, oroot, root, k);
		}
		kill_cell(st, (uint32_t)root, off, k, 0);
		put_cell(st, &(CellRef){ .root = (uint32_t)root, .off = off, .id = id, .k = k, .space = 0 });
		if (type_kind(st->fn->reg_types[root]) == TK_SLICE
				&& id >= 0 && st->d->idents[id].desc_root < 0)
			st->d->idents[id].desc_root = root;
		if (type_kind(st->fn->reg_types[root]) == TK_PTR && (uint32_t)root < st->nn) {
			st->regs[root].prov = id;
			st->regs[root].derived = -1;
		}
		touch_ident(st, id, k);
		return 1;
	}
	if (st->summary && root == ALIAS_SRET) return 1;
	if (root >= 0 && off > 0 && cell_space(st, (uint32_t)root, local)) {
		kill_cell(st, (uint32_t)root, off, k, space);
		put_cell(st, &(CellRef){ .root = (uint32_t)root, .off = off, .id = id, .k = k, .space = space });
		touch_ident(st, id, k);
		return 1;
	}
	if (root >= 0 && field_type_at(st, (uint32_t)root, off) != TYPE_ERROR) {
		kill_cell(st, (uint32_t)root, off, k, 0);
		put_cell(st, &(CellRef){ .root = (uint32_t)root, .off = off, .id = id, .k = k, .space = 0 });
		touch_ident(st, id, k);
		return 1;
	}
	return 0;
}

void handle_store_ident (FnState *st, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	uint32_t k = c->k;
	int32_t id = c->id;

	if (handle_store_space(st, c)) return;
	if (handle_store_local(st, c)) return;
	if (root == ALIAS_SRET) {
		st->d->idents[id].returned = 1;
		st->d->idents[id].escaped = 1;
		touch_ident(st, id, k);
		return;
	}
	if (root >= 0 && dyn_mark(st, root, id, k)) return;
	st->d->idents[id].escaped = 1;
}
int32_t load_source_root (FnState *st, uint32_t reg, uint32_t k, int64_t *off)
{
	int32_t di = last_def_before(st, reg, k);

	if (di < 0) return -1;
	IRInstr *d = st->ir->instrs + st->start + (uint32_t)di;

	if (d->op != IR_LD_PTR && d->op != IR_LD_LOCAL) return -1;
	if (!(d->src1 < st->nn) || st->regs[d->src1].alias < 0) return -1;
	*off = st->regs[d->src1].alias_off + d->imm64;
	return st->regs[d->src1].alias;
}

static int copy_class_field (FnState *st, int32_t root, int64_t off, uint32_t k, int32_t srcroot, uint8_t space)
{
	TypeId ft = field_type_at(st, (uint32_t)root, off);
	int32_t tid = st->root_init[srcroot];

	if (ft == TYPE_ERROR || type_kind(ft) != TK_CLASS) return 0;
	if (type_canon(ft) != type_canon(st->fn->reg_types[srcroot])) return 0;
	int32_t at = find_cell(st, (uint32_t)root, off, space);
	uint32_t sym = st->d->idents[tid].destroy_sym;

	if (at >= 0) {
		if ((int32_t)st->cells[at].ident != tid) {
			kill_cell(st, (uint32_t)root, off, k, space);
			field_forget(st, (uint32_t)root, off);
		}
	} else field_forget(st, (uint32_t)root, off);
	st->d->idents[tid].escaped = 1;
	make_field_ident(st, &(CellRef){ .root = (uint32_t)root, .off = off, .k = k, .space = space }, sym);
	at = find_cell(st, (uint32_t)root, off, space);
	if (at >= 0) {
		Ident *fid = st->d->idents + st->cells[at].ident;

		set_alias_of(st, (int32_t)st->cells[at].ident, tid);
		fid->alias_gen = st->root_gen[srcroot];
	}
	return 1;
}

void handle_store_copy (FnState *st, IRInstr *in, uint32_t k, int32_t root, int64_t off, uint8_t space)
{
	if (root < 0 || !(in->src2 < st->nn)) return;
	int32_t srcroot = st->regs[in->src2].load_root;

	if (srcroot < 0) {
		int64_t soff = -1;

		srcroot = load_source_root(st, in->src2, k, &soff);
		if (soff != 0) srcroot = -1;
	}
	if (srcroot >= 0 && srcroot != root && st->root_init[srcroot] >= 0
			&& copy_class_field(st, root, off, k, srcroot, space))
		return;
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
	int64_t *list = pointee ? st->sum.ret_plist : st->sum.ret_list;
	uint32_t *pn = pointee ? &st->sum.ret_plist_n : &st->sum.ret_list_n;
	uint32_t *pc = pointee ? &st->sum.ret_plist_cap : &st->sum.ret_list_cap;
	int64_t code = ((int64_t)(i + 1) << 32) | (uint32_t)id;

	if (*pn >= *pc) {
		uint32_t cap = *pc ? *pc * 2 : 16;

		list = arena_realloc(st->ir->arena, list,
				sizeof(int64_t) * *pc, sizeof(int64_t) * cap);
		*pc = cap;
		if (pointee) st->sum.ret_plist = list;
		else st->sum.ret_list = list;
	}
	list[(*pn)++] = code;
}

void ret_track (FnState *st, uint32_t i, int32_t id, int is_value)
{
	if (i >= st->sum.ret_n) return;
	if (st->sum.ret_ids[i] == RET_UNSET) st->sum.ret_ids[i] = id;
	else if (st->sum.ret_ids[i] != id) st->sum.ret_ids[i] = RET_CONFLICT;
	if (id >= 0 && st->sum.ret_dsym && st->d->idents[id].inited
			&& st->d->idents[id].destroy_sym != NO_SYMBOL) {
		uint32_t dsym = st->d->idents[id].destroy_sym;
		int concrete = st->d->idents[id].concrete != 0;

		if (st->sum.ret_dsym_state[i] == 0) {
			st->sum.ret_dsym_state[i] = concrete ? 1 : 2;
			st->sum.ret_dsym[i] = dsym;
		} else if (st->sum.ret_dsym_state[i] == 1
				&& (!concrete || st->sum.ret_dsym[i] != dsym))
			st->sum.ret_dsym_state[i] = 2;
	}
	ret_list_add(st, i, id, 0);
	if (id < 0 || !is_value) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df;

		if (st->snap_ident[s] != id) continue;
		df = st->ir->defers + st->defer_list[s];
		if (df->smart) {
			Ident *p = st->d->idents + id;

			df->returns_value = 1;
			df->ret_slot = i;
			if (p->kind == IDENT_HEAP && p->owned)
				df->ret_owned_seen = 1;
			else
				df->ret_borrowed_seen = 1;
		}
	}
}

void ret_track_pointee (FnState *st, uint32_t i, int32_t id)
{
	if (i >= st->sum.ret_n || !st->sum.ret_pointee_ids) return;
	if (st->sum.ret_pointee_ids[i] == -1) st->sum.ret_pointee_ids[i] = id;
	else if (st->sum.ret_pointee_ids[i] != id) st->sum.ret_pointee_ids[i] = -2;
	ret_list_add(st, i, id, 1);
}


