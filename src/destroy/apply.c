#include "destroy/analysis.h"

static const char *bad_release_slice (FnState *st, Repr *r, uint32_t k)
{
	const char *what = NULL;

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
	return what;
}

static void warn_bad_release (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	if (!st->record || !(reg < st->nn) || !callee) return;
	Repr *r = st->regs + reg;
	IRInstr *in = st->ir->instrs + st->start + k;
	const char *what = NULL;
	int loaded_global = 0;

	if (!in->line) return;
	if (r->gref == -2) what = "a string literal";
	else if (r->gref >= 0) {
		Ident *gp = st->d->idents + r->gref;

		if (!(gp->owned || (gp->pub && gp->is_const && gp->inited))) {
			if (r->addr_global) what = "a global or static variable";
			else loaded_global = 1;
		}
	}
	else if (r->alias >= 0) what = "a local variable";
	else if (r->prov >= 0 && st->d->idents[r->prov].kind == IDENT_STACK)
		what = "a stack value";
	else if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn
			&& st->root_init[r->load_root] >= 0
			&& st->d->idents[st->root_init[r->load_root]].kind == IDENT_STACK)
		what = "stack storage";
	else if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn
			&& type_kind(st->fn->reg_types[r->load_root]) == TK_SLICE)
		what = bad_release_slice(st, r, k);
	if (!what && !loaded_global) return;
	if (loaded_global)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
				"passing a pointer loaded from a global or static variable to '%.*s',"
				" which releases it; the compiler cannot prove the memory comes"
				" from the allocator",
				(int)callee->len, callee->name);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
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
		fire_drop_defers(st, id, reg, k, 1);
		p->released = 1;
		record_rel_site(st, id, k);
		global_by(p, callee);
		destroy_mark_dead(st, id);
		return;
	}
	if (r->gref >= 0) {
		Ident *p = st->d->idents + r->gref;

		global_diag(st, r->gref, k);
		p->released = 1;
		global_by(p, callee);
		destroy_mark_dead(st, r->gref);
		return;
	}
	if (r->alias >= 0 && st->root_init[r->alias] >= 0) {
		st->d->idents[st->root_init[r->alias]].released = 1;
		record_rel_site(st, st->root_init[r->alias], k);
	}
}

static int param_consume_pointee (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);

	if (root < 0) return 0;
	int32_t at = find_cell(st, (uint32_t)root, off, 1);

	if (at < 0) return 0;
	int32_t id = (int32_t)st->cells[at].ident;
	Ident *p = st->d->idents + id;

	fire_drop_defers(st, id, reg, k, 1);
	p->released = 1;
	record_rel_site(st, id, k);
	global_by(p, callee);
	destroy_mark_dead(st, id);
	return 1;
}

void param_consume (FnState *st, uint32_t reg, IRFn *callee, uint32_t k)
{
	Repr *r = st->regs + reg;

	if (r->alias >= 0) {
		int32_t at = find_cell(st, (uint32_t)r->alias, r->alias_off, 0);

		if (at >= 0) {
			int32_t id = (int32_t)st->cells[at].ident;
			Ident *p = st->d->idents + id;

			fire_drop_defers(st, id, reg, k, 1);
			p->released = 1;
			record_rel_site(st, id, k);
			global_by(p, callee);
			destroy_mark_dead(st, id);
			return;
		}
		if ((uint32_t)r->alias < st->nn && st->regs[r->alias].prov >= 0) {
			int32_t id = st->regs[r->alias].prov;
			Ident *p = st->d->idents + id;

			fire_drop_defers(st, id, reg, k, 1);
			p->released = 1;
			record_rel_site(st, id, k);
			global_by(p, callee);
			destroy_mark_dead(st, id);
			return;
		}
	} else if (param_consume_pointee(st, reg, callee, k)) return;
	release_value(st, reg, callee, k);
}

static void param_own_old (FnState *st, IRFn *fn, CellRef *c, uint32_t slot, int32_t old)
{
	uint32_t root = c->root;
	int64_t off = c->off;
	uint32_t k = c->k;
	uint8_t space = c->space;
	int32_t at = find_cell(st, root, off, space);
	int annotated = fn->param_annot && slot < fn->param_count
			&& (fn->param_annot[slot] & IR_PARAM_CELL);
	int written = fn->param_pointee_written && slot < fn->param_count
			&& fn->param_pointee_written[slot];

	if (written && fn->count > 0) {
		if (at >= 0)
			kill_cell(st, root, off, k, space);
		else if (!holder_live_after(st, old, root, k)) {
			RowSpec dth = { .id = old, .reg = root, .use_k = k,
					.point = k, .cell = 0, .before = 1, .owns = 1,
					.space = space };

			st->d->idents[old].exit_scheduled = 1;
			destroy_mark_dead(st, old);
			add_insert(st, &dth);
		} else
			st->d->idents[old].escaped = 1;
	} else if (at >= 0) {
		if (fn->count > 0 && !annotated)
			kill_cell(st, root, off, k, space);
		else
			st->d->idents[old].escaped = 1;
	} else {
		st->d->idents[old].escaped = 1;
		if (!has_other_holder(st, old, root))
			destroy_mark_dead(st, old);
	}
}

static void param_own_finish (FnState *st, IRFn *fn, uint32_t slot, CellRef *c)
{
	Ident *p = st->d->idents + c->id;

	p->owned = 1;
	p->pointee_owned = 0;
	p->release_sym = fn->param_cell_release[slot];
	p->cell_type = fn->param_cell_type[slot];
	put_cell(st, c);
	if (!c->space && c->off == 0 && c->root < st->nn && !st->regs[c->root].dead) {
		st->regs[c->root].prov = c->id;
		st->regs[c->root].derived = -1;
	}
	touch_ident(st, c->id, c->k);
}

void param_own (FnState *st, IRFn *fn, uint32_t reg, uint32_t slot, uint32_t k)
{
	Repr *r = st->regs + reg;
	uint32_t root;
	int64_t off = 0;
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
	int32_t id = slotmap_get(&st->pcell_ids, k, slot);

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		slotmap_set(st, &st->pcell_ids, k, slot, id);
	}
	int32_t at = find_cell(st, root, off, space);
	int32_t old = at >= 0 ? (int32_t)st->cells[at].ident : -1;

	if (old < 0 && !space && off == 0 && root < st->nn)
		old = st->regs[root].prov;
	if (old >= 0 && old != id) {
		CellRef c = { .root = root, .off = off, .k = k, .space = space };

		param_own_old(st, fn, &c, slot, old);
	}
	CellRef c = { .root = root, .off = off, .id = id, .k = k, .space = space };

	param_own_finish(st, fn, slot, &c);
}
void fire_drop_defers (FnState *st, int32_t id, uint32_t reg, uint32_t k, int owns)
{
	RowSpec dth = { .id = id, .reg = reg, .off = 0, .use_k = k, .point = k,
			.cell = 0, .before = 1, .owns = (uint8_t)owns, .sticky = 1 };

	add_insert(st, &dth);
}

static void schedule_owner_fields (FnState *st, int32_t id, uint32_t k)
{
	if (!st->record || st->summary || id < 0) return;
	Ident *p = st->d->idents + id;

	if (p->field_child < 0) return;
	uint32_t point = k + 1;
	RowSpec dth = { .id = id, .reg = p->root, .off = 0, .use_k = point,
			.point = point, .cell = 0, .before = 1, .owns = 1 };

	uint32_t bc = st->d->insert_count;

	add_insert(st, &dth);
	if (st->d->insert_count == bc) return;
	uint32_t j = st->d->insert_count;
	while (j > bc) {
		j--;
		if (st->d->inserts[j].fn != st->fidx || st->d->inserts[j].point != point) continue;
		if (st->d->inserts[j].ident == (uint32_t)id) {
			st->d->inserts[j].fields_only = 1;
			st->d->inserts[j].skip_destroy = 0;
		}
	}
}

static void drop_mark_by (Ident *p, IRFn *callee)
{
	if (p->by || !callee) return;
	p->by = callee->name;
	p->by_len = callee->len;
}

static void drop_global_value (FnState *st, int32_t gref, uint32_t k, IRFn *callee)
{
	Ident *g = st->d->idents + gref;

	global_diag(st, gref, k);
	g->dropped = 1;
	global_by(g, callee);
	destroy_mark_dead(st, gref);
}

static void drop_alias_value (FnState *st, Repr *r, uint32_t reg, uint32_t k, IRFn *callee)
{
	int32_t rid = st->root_init[r->alias];
	Ident *p = st->d->idents + rid;

	p->dropped = 1;
	drop_mark_by(p, callee);
	destroy_mark_dead(st, rid);
	st->regs[r->alias].dead = 1;
	record_rel_site(st, rid, k);
	add_pre_only_row(st, rid, reg, k);
	fire_drop_defers(st, rid, (uint32_t)r->alias, k, 1);
	schedule_owner_fields(st, rid, k);
}

static void drop_value (FnState *st, uint32_t reg, uint32_t k, IRFn *callee)
{
	record_release(st, reg, k);
	Repr *r = st->regs + reg;
	int32_t id = value_ident(st, reg);

	if (id < 0) {
		if (r->gref >= 0) drop_global_value(st, r->gref, k, callee);
		else if (r->alias >= 0 && st->root_init[r->alias] >= 0)
			drop_alias_value(st, r, reg, k, callee);
		return;
	}
	Ident *p = st->d->idents + id;

	release_elem_cells(st, r, k);
	p->dropped = 1;
	record_rel_site(st, id, k);
	drop_mark_by(p, callee);
	destroy_mark_dead(st, id);
	if (p->owner_id >= 0) field_unlink(st, id);
	add_pre_only_row(st, id, reg, k);
	if (!has_holder(st, id))
		fire_drop_defers(st, id, reg, k, r->prov >= 0);
	schedule_owner_fields(st, id, k);
}

static int32_t global_ref_of (FnState *st, uint32_t reg, int64_t *off)
{
	*off = 0;
	for (uint32_t hop = 0; hop < 16 && reg < st->nn; hop++) {
		Repr *r = st->regs + reg;

		if (r->gref >= 0) return r->gref;
		if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn) {
			*off += r->load_off;
			reg = (uint32_t)r->load_root;
			continue;
		}
		if (r->alias >= 0 && (uint32_t)r->alias < st->nn) {
			*off += r->alias_off;
			reg = (uint32_t)r->alias;
			continue;
		}
		if (r->origin >= 0 && (uint32_t)r->origin != reg) {
			reg = (uint32_t)r->origin;
			continue;
		}
		break;
	}
	return -1;
}

static int reinit_global_field (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	int64_t off = 0;
	int32_t gid = global_ref_of(st, reg, &off);

	if (gid < 0 || (uint32_t)gid >= st->d->ident_count) return 0;
	uint32_t gi = st->d->idents[gid].root;

	if (gi >= st->ir->global_count) return 0;
	IRGlobal *gl = st->ir->globals + gi;
	TypeKind gk = type_kind(type_repr(gl->type));

	if (gk != TK_STRUCT && gk != TK_ARRAY) return 0;
	TypeId ft = agg_type_at(gl->type, off);

	if (ft == TYPE_ERROR || type_kind(type_repr(ft)) != TK_CLASS) return 0;
	uint32_t dsym = construct_sym(st->d, ft, sym);
	int32_t fid = new_ident(st, IDENT_STACK, k, gi);

	if (fid < 0) return 1;
	Ident *fp = st->d->idents + fid;

	fp->inited = 1;
	fp->destroy_sym = dsym;
	fp->cell_type = ft;
	CellRef cell = { .root = gi, .off = off, .id = fid, .k = k, .space = 0 };

	record_global_elem(st, gid, &cell);
	Ident *gp = st->d->idents + gid;

	gp->inited = 1;
	if (dsym != NO_SYMBOL) gp->destroy_sym = dsym;
	mark_live(st, gid);
	purge_inserts(st, gid);
	touch_ident(st, gid, k);
	return 1;
}

static void reinit_value (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	Repr *r = st->regs + reg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if ((sym == NO_SYMBOL || sym == 0) && reg < st->nn)
		sym = class_sym_of(st->d, st->fn->reg_types[reg]);
	if (reg < st->nn) sym = construct_sym(st->d, st->fn->reg_types[reg], sym);

	if (id >= 0) {
		Ident *p = st->d->idents + id;

		p->inited = 1;
		p->dropped = 0;
		if (p->kind == IDENT_HEAP) p->concrete = 1;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
		mark_live(st, id);
		purge_inserts(st, id);
		return;
	}
	if (r->gref >= 0 || (r->load_root >= 0
			&& r->load_root < (int32_t)st->nn)) {
		if (reinit_global_field(st, reg, sym, k)) return;
	}
	if (r->gref >= 0) {
		Ident *p = st->d->idents + r->gref;

		p->inited = 1;
		p->dropped = 0;
		if (sym != NO_SYMBOL && p->root < st->ir->global_count)
			sym = construct_sym(st->d, st->ir->globals[p->root].type, sym);
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
		mark_live(st, r->gref);
		purge_inserts(st, r->gref);
		touch_ident(st, r->gref, k);
		return;
	}
	if (r->alias >= 0 && st->root_init[r->alias] >= 0) mark_live(st, st->root_init[r->alias]);
	make_stack_ident(st, reg, sym, k);
}

static void warn_maybe_release (FnState *st, int32_t id, IRFn *callee, uint32_t k)
{
	IRInstr *in = st->ir->instrs + st->start + k;
	uint16_t len = 0;
	const char *name = ident_name(st, id, &len);
	uint16_t line = in->line ? in->line : 1;
	uint16_t col = in->col ? in->col : 1;

	if (name)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, len },
				"'%.*s' is passed to '%.*s', which releases it only on"
				" some paths; it may leak on the others and will not be"
				" released automatically",
				(int)len, name, (int)callee->len, callee->name);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"owned value is passed to '%.*s', which releases it only"
				" on some paths; it may leak on the others and will not"
				" be released automatically",
				(int)callee->len, callee->name);
}

static void maybe_release_value (FnState *st, uint32_t reg, IRFn *callee, uint32_t k, int cells)
{
	Repr *r = st->regs + reg;
	int32_t id = value_ident(st, reg);

	if (id < 0 && r->alias >= 0 && st->root_init)
		id = st->root_init[r->alias];
	uint8_t owned = 0;
	uint8_t first = 0;

	if (id >= 0) {
		Ident *p = st->d->idents + id;

		owned = p->owned || (p->kind == IDENT_STACK && p->inited);
		first = p->escape_why != ESC_WHY_MAYBE;
		if (!owned || p->returned || p->borrowed || p->released || p->dropped)
			owned = 0;
		if (st->summary && !p->may_released) p->may_released = 1;
	}
	escape_arg(st, r, cells, reg);
	if (id >= 0) st->d->idents[id].escape_why = ESC_WHY_MAYBE;
	if (owned && first && st->record && !st->summary && callee
			&& k < st->count)
		warn_maybe_release(st, id, callee, k);
}

void apply_effect (FnState *st, EffectSpec *e)
{
	uint32_t reg = e->reg;
	uint8_t eff = e->eff;
	uint32_t sym = e->sym;
	uint32_t k = e->k;
	IRFn *callee = e->callee;
	int cells = e->cells;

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
	case IR_EFFECT_MAYBE_RELEASED:
		maybe_release_value(st, reg, callee, k, cells);
		break;
	default: escape_arg(st, st->regs + reg, cells, reg); break;
	}
}

static void warn_dead_use (FnState *st, int32_t id, uint32_t k, Ident *p)
{
	IRInstr *in = st->ir->instrs + st->start + k;
	uint16_t len = 0;
	const char *name = in->line ? ident_name(st, id, &len) : NULL;

	if (!name && p->root < st->nn) name = local_name(st, p->root, &len);
	if (!name || !st->record || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	p->warned = 1;
	const char *by = p->by ? p->by : "?";
	uint16_t by_len = p->by ? p->by_len : 1;

	if (p->released)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
				"'%.*s' was released by '%.*s'; use after releasing",
				(int)len, name, (int)by_len, by);
	else if (p->may_released && !p->released && !p->dropped)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
				"'%.*s' may have been released on some paths"
				" ('%.*s'); possible use after releasing",
				(int)len, name, (int)by_len, by);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
				"'%.*s' was dropped by '%.*s'; use after dropping",
				(int)len, name, (int)by_len, by);
}

void touch_cell_addr (FnState *st, uint32_t reg, uint32_t k)
{
	if (reg >= st->nn) return;
	Repr *r = st->regs + reg;
	int32_t root = -1;
	int64_t off = 0;

	if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn) {
		TypeKind k = type_kind(type_repr(st->fn->reg_types[reg]));

		if (r->alias < 0 && k != TK_STRUCT && k != TK_CLASS
				&& k != TK_ARRAY && k != TK_SLICE)
			return;
		root = r->load_root;
		off = r->alias >= 0 ? r->alias_off : r->load_off;
	} else if (r->alias >= 0 && (uint32_t)r->alias < st->nn) {
		root = r->alias;
		off = r->alias_off;
	}
	if (root < 0) return;
	for (uint8_t space = 0; space <= 2; space++) {
		if (space == 1) continue;
		int32_t at = find_cell(st, (uint32_t)root, off, space);

		if (at >= 0) {
			st->cells[at].use_k = k;
			touch_ident(st, (int32_t)st->cells[at].ident, k);
		}
	}
}

void touch_reg (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	int32_t warn_id = r->prov >= 0 ? r->prov : r->gref;

	if (warn_id < 0 && st->root_init && reg < st->nn)
		warn_id = st->root_init[reg];
	IRInstr *in = st->ir->instrs + st->start + k;
	int vptr_store = in->op == IR_STR_PTR && in->src2 < st->nn
			&& st->regs[in->src2].addr_global;
	uint8_t org = st->ir->origins[st->start + k];

	if (warn_id >= 0 && !st->d->idents[warn_id].name) {
		if (r->prov >= 0 || r->gref >= 0) {
			uint16_t len = 0;
			const char *name = local_name(st, reg, &len);

			if (!name && r->load_root >= 0)
				name = local_name(st, (uint32_t)r->load_root, &len);
			if (!name && r->alias >= 0)
				name = local_name(st, (uint32_t)r->alias, &len);
			if (name) {
				st->d->idents[warn_id].name = name;
				st->d->idents[warn_id].name_len = len;
			}
		}
	}
	if (!st->in_args && r->dead && warn_id >= 0 && !vptr_store
			&& org != IR_ORIGIN_LIFECYCLE_TARGET) {
		Ident *p = st->d->idents + warn_id;

		if (!p->warned && (p->released || p->dropped))
			warn_dead_use(st, warn_id, k, p);
	}
	if (!st->in_args && r->may_dead && warn_id >= 0
			&& org != IR_ORIGIN_LIFECYCLE_TARGET) {
		Ident *p = st->d->idents + warn_id;

		if (!p->warned && p->may_released && !p->released && !p->dropped)
			warn_dead_use(st, warn_id, k, p);
	}
	if (r->prov >= 0) touch_ident(st, r->prov, k);
	if (r->derived >= 0) touch_ident(st, r->derived, k);
	if (r->gref >= 0) touch_ident(st, r->gref, k);
	if (r->alias >= 0) touch_root(st, (uint32_t)r->alias, k);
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


static int defer_alias_alive (FnState *st, uint32_t dst, int32_t id, uint32_t k)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (r == dst || st->regs[r].dead || st->regs[r].prov != id) continue;
		if (reg_live_out(st, st->block_of[k], r)) return 1;
		for (uint32_t u = k + 1; u < st->bend; u++) {
			IRInstr *ui = st->ir->instrs + st->start + u;
			uint8_t org = st->ir->origins[st->start + u];

			if (org == IR_ORIGIN_DEFER_CLONE || org == IR_ORIGIN_DEFER_ANCHOR) continue;
			if (ui->dst == r) break;
			if (ui->src1 == r || ui->src2 == r || (ui->op == IR_SELECT && ui->cond == r))
				return 1;
		}
	}
	return 0;
}

static void defer_move_fire (FnState *st, uint32_t dst, uint32_t src, uint32_t k)
{
	if (!st->record) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || df->cell_target || df->var_reg != dst) continue;
		if (type_kind(type_repr(df->var_type)) != TK_PTR) continue;
		if (st->snap_ident[s] < 0) continue;
		if (dst >= st->nn || st->regs[dst].prov != st->snap_ident[s]) continue;
		if (st->snap_gen[s] != st->root_gen[dst]) continue;
		if (value_ident(st, src) == st->snap_ident[s]) continue;
		if (defer_alias_alive(st, dst, st->snap_ident[s], k)) continue;
		RowSpec rs = { .id = st->snap_ident[s], .reg = dst, .point = k, .before = 1 };

		add_defer_rows(st, &rs, NULL);
		if (st->block_of && block_in_cycle(st, st->block_of[k])) {
			RowSpec pr = rs;

			pr.owns = 1;
			pr.point = k;
			pr.before = 1;
			if (!plain_row_exists(st, &pr)) add_row(st, &pr);
		}
		st->root_gen[dst]++;
	}
}

int block_in_cycle (FnState *st, uint32_t b);

static uint32_t loop_guard_get (FnState *st, uint32_t k)
{
	Destroyer *d = st->d;

	for (uint32_t i = 0; i < d->loop_guard_count; i++)
		if (d->loop_guards[i].fn == st->fidx && d->loop_guards[i].set_k == k)
			return i + 1;
	if (d->loop_guard_count >= d->loop_guard_cap) {
		uint32_t old = d->loop_guard_cap;
		uint32_t cap = old ? old * 2 : 8;
		LoopGuard *fresh = arena_alloc_block(st->ir->arena,
				sizeof(LoopGuard) * cap);

		if (old) memcpy(fresh, d->loop_guards, sizeof(LoopGuard) * old);
		d->loop_guards = fresh;
		d->loop_guard_cap = cap;
	}
	d->loop_guards[d->loop_guard_count] = (LoopGuard){ st->fidx, k, NO_REG };
	return ++d->loop_guard_count;
}

static int plain_row_for_reg_before (FnState *st, uint32_t reg, uint32_t k)
{
	uint32_t b = st->block_of[k];

	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn != st->fidx || in->defer != NO_DEFER || in->cell
				|| in->global || in->reg != reg) continue;
		if (in->point > k || in->point >= st->count) continue;
		if (st->block_of[in->point] != b) continue;
		return 1;
	}
	return 0;
}

static int loop_self_overwrite (FnState *st, uint32_t dst, uint32_t src, uint32_t k, int32_t *out_id)
{
	if (!(dst < st->nn) || !(src < st->nn) || !st->block_of) return 0;
	Repr *dr = st->regs + dst;
	Repr *sr = st->regs + src;
	int32_t old = dr->prov >= 0 ? dr->prov : dr->derived;
	int32_t nw = sr->prov >= 0 ? sr->prov : sr->derived;

	if (nw < 0 || (old >= 0 && old != nw)) return 0;
	if (!local_name(st, dst, &(uint16_t){0})) return 0;
	if (!block_in_cycle(st, st->block_of[k])) return 0;
	Ident *p = st->d->idents + nw;

	if (p->kind != IDENT_HEAP || !p->owned || p->dropped || p->released)
		return 0;
	if (old < 0 && (!reg_live_out(st, st->block_of[k], dst)
			|| plain_row_for_reg_before(st, dst, k)))
		return 0;
	*out_id = nw;
	return 1;
}

static void copy_repr_move (FnState *st, uint32_t dst, uint32_t src, uint32_t k)
{
	defer_move_fire(st, dst, src, k);
	int32_t ow = -1;

	if (st->record && loop_self_overwrite(st, dst, src, k, &ow)) {
		Ident *p = st->d->idents + ow;
		uint32_t gid = loop_guard_get(st, k);
		RowSpec rs = {
			.id = ow, .reg = dst, .point = k,
			.before = 1, .owns = 1, .guard = gid
		};
		int blocked = 0;

		p->may_null = 1;
		add_defer_rows(st, &rs, &blocked);
		if (!blocked && st->d->defer_mode != DESTROY_DEFER_ONLY && !plain_row_exists(st, &rs)) {
			uint32_t bc = st->d->insert_count;

			add_row(st, &rs);
			if (st->d->insert_count > bc) {
				Insertion *ins = st->d->inserts + st->d->insert_count - 1;

				ins->guard = gid;
				ins->snap_owned = p->owned;
				ins->snap_inited = p->inited;
				ins->snap_destroy = p->destroy_sym;
				ins->snap_release = p->release_sym;
			}
		}
	}
}

void copy_repr (FnState *st, uint32_t dst, uint32_t src, uint32_t k, uint8_t op)
{
	if (op == IR_MOVE) copy_repr_move(st, dst, src, k);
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
	if (d->prov >= 0 && local_name(st, dst, &(uint16_t){0}))
		st->d->idents[d->prov].home_reg = dst;
	st->use_k[dst] = k;
}

void handle_const (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (!(in->dst < st->nn)) return;
	st->regs[in->dst].is_const = 1;
	st->regs[in->dst].const_val = in->imm64;
}

void handle_addr_local (FnState *st, IRInstr *in, uint32_t k)
{
	close_temp_slot(st, in->src1, k);
	touch_reg(st, in->src1, k);
	kill_reg(st, in->dst, k);
	if (!(in->dst < st->nn) || !(in->src1 < st->nn)) return;
	st->regs[in->dst].alias = (int32_t)in->src1;
	touch_root(st, in->src1, k);
}

void handle_global_read (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t id = global_ident(st, in->target, k);

	kill_reg(st, in->dst, k);
	if (id < 0 || !(in->dst < st->nn)) return;
	st->regs[in->dst].gref = id;
	if (in->op == IR_ADDR_GLOBAL) st->regs[in->dst].addr_global = 1;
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
		g->may_null |= p->may_null;
		if (p->owned) g->release_sym = p->release_sym;
		if (p->destroy_sym != NO_SYMBOL) g->destroy_sym = p->destroy_sym;
		p->escaped = 1;
		p->returned = 1;
		return;
	}
	if (r->gref >= 0) d->idents[r->gref].escaped = 1;
}

static void cycle_push (FnState *st, uint32_t s, uint32_t *sp)
{
	if (st->seen[s]) return;
	st->seen[s] = 1;
	st->stk[(*sp)++] = s;
}

int block_in_cycle (FnState *st, uint32_t b)
{
	if (b >= st->block_n) return 0;
	uint32_t sp = 0;

	memset(st->seen, 0, st->block_n);
	for (uint32_t i = 0; i < st->cfg.blocks[b].succ_count; i++)
		cycle_push(st, st->cfg.blocks[b].succ[i], &sp);
	int found = 0;

	while (sp && !found) {
		uint32_t x = st->stk[--sp];

		if (x == b) {
			found = 1;
			break;
		}
		for (uint32_t i = 0; i < st->cfg.blocks[x].succ_count; i++)
			cycle_push(st, st->cfg.blocks[x].succ[i], &sp);
	}
	return found;
}

static int ident_in_family (Destroyer *d, int32_t j, int32_t prev)
{
	for (int hop = 0; hop < 64 && j >= 0; hop++) {
		if (j == prev) return 1;
		j = d->idents[j].alias_of;
	}
	return 0;
}

static int global_reg_held (FnState *st, uint32_t r, int32_t prev, int32_t gid, uint32_t k)
{
	Repr *rp = st->regs + r;
	int32_t j = rp->prov >= 0 ? rp->prov : rp->derived;

	if (rp->dead) return 0;
	int match = j >= 0 && ident_in_family(st->d, j, prev);
	match |= rp->gref == gid;
	match |= st->root_init[r] == prev || st->root_ids[r] == prev;
	return match && (reg_live_out(st, st->block_of[k], r)
			|| reg_used_after(st, r, k));
}

int global_prev_held (FnState *st, int32_t prev, int32_t gid, uint32_t k)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (global_reg_held(st, r, prev, gid, k)) return 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead
				&& ident_in_family(st->d, (int32_t)st->cells[i].ident, prev))
			return 1;
	for (uint32_t g = 0; g < st->d->global_count; g++) {
		int32_t val;

		if (st->d->global_ids[g] == gid || !st->d->global_value) continue;
		val = st->d->global_value[g];
		if (val >= 0 && ident_in_family(st->d, val, prev)) return 1;
	}
	return 0;
}

void global_kill_row (FnState *st, int32_t gid, uint32_t target, uint32_t k)
{
	Destroyer *d = st->d;

	if (d->insert_count >= d->insert_cap) return;
	Insertion *ins = d->inserts + d->insert_count++;
	ins->fn = st->fidx;
	ins->point = k;
	ins->ident = (uint32_t)gid;
	ins->reg = target;
	ins->birth = d->idents[gid].birth;
	ins->off = 0;
	ins->before = 1;
	ins->cell = 0;
	ins->global = 1;
	ins->space = 0;
	ins->edge = 1;
	ins->skip_destroy = 0;
	ins->defer = NO_DEFER;
	ins->snap_owned = d->idents[gid].owned;
	ins->snap_inited = d->idents[gid].inited;
	ins->snap_destroy = d->idents[gid].destroy_sym;
	ins->snap_release = d->idents[gid].release_sym;
	ins->dyn_kill = 0;
	ins->dyn_reg = NO_REG;
	ins->dyn_type = TYPE_VOID;
	ins->guard = 0;
	ins->fields_only = 0;
	ins->pre_only = 0;
	ins->capture = 0;
	ins->arm_write = 0;
	ins->pre_idx = 0;
	ins->arm_global = 0;
	ins->arm_idx = 0;
}

typedef struct GlobalStoreSpec {
	FnState *st;
	Ident *p;
	int32_t gid;
	int32_t prev;
	int32_t vid;
	uint32_t target;
	uint32_t k;
	uint32_t reg;
} GlobalStoreSpec;

static int global_overwrite_kill (GlobalStoreSpec *sp, IRGlobal *gl)
{
	TypeId gt = type_repr(gl->type);
	int ptr_like = type_kind(gt) == TK_PTR || type_kind(gt) == TK_SLICE;

	if (gl->is_extern || (gl->is_pub && !gl->is_const)) return 0;
	if (!ptr_like || sp->vid < 0 || sp->vid == sp->prev) return 0;
	if (!sp->st->d->idents[sp->vid].owned && !sp->st->d->idents[sp->vid].inited)
		return 0;
	if (sp->prev >= 0) {
		if (!sp->st->d->idents[sp->prev].owned
				&& !sp->st->d->idents[sp->prev].inited)
			return 0;
		return !global_prev_held(sp->st, sp->prev, sp->gid, sp->k);
	}
	return block_in_cycle(sp->st, sp->st->block_of[sp->k])
		|| !fn_runs_once(sp->st->ir, sp->st->fidx);
}

static void global_clear_owner (Ident *p)
{
	p->owned = 0;
	p->inited = 0;
	p->destroy_sym = NO_SYMBOL;
	p->release_sym = NULL;
	p->escaped = 0;
	p->released = 0;
	p->dropped = 0;
	p->returned = 0;
	p->may_null = 0;
}

static int global_prev_killable (GlobalStoreSpec *sp)
{
	if (sp->prev < 0) return 0;
	Ident *pp = sp->st->d->idents + sp->prev;
	if (!pp->owned && !pp->inited) return 0;
	return !global_prev_held(sp->st, sp->prev, sp->gid, sp->k);
}

static int global_kill_prev (GlobalStoreSpec *sp)
{
	if (!global_prev_killable(sp)) return 0;
	global_kill_row(sp->st, sp->gid, sp->target, sp->k);
	return 1;
}

static void global_store_borrowed (GlobalStoreSpec *sp)
{
	global_kill_prev(sp);
	global_clear_owner(sp->p);
	sp->p->stored = 1;
	if (sp->st->d->global_value)
		sp->st->d->global_value[sp->target] = sp->vid;
}

static void global_replace_owner (FnState *st, int32_t gid, int32_t vid)
{
	Ident *p = st->d->idents + gid;
	Ident *vp = st->d->idents + vid;

	p->owned = vp->owned;
	p->inited = vp->inited;
	p->destroy_sym = vp->destroy_sym;
	p->release_sym = vp->owned ? vp->release_sym : NULL;
	p->may_null = vp->may_null;
	p->escaped = 0;
	p->dropped = 0;
	p->released = 0;
	p->returned = 0;
	vp->escaped = 1;
	vp->returned = 1;
}

static void global_birth_from_decl (FnState *st, Ident *vp, uint32_t target)
{
	SymbolTable *tab = st->ir->symtab;

	for (uint32_t si = 0; si < tab->count; si++) {
		Symbol *sym = tab->symbols + si;

		if (sym->kind == SYMBOL_VAR && sym->ir_id == target
				&& sym->decl < st->ir->ast->count) {
			vp->birth_line = st->ir->ast->nodes[sym->decl].line;
			vp->birth_col = st->ir->ast->nodes[sym->decl].col;
			break;
		}
	}
}

static void global_store_frozen (FnState *st, GlobalStoreSpec *sp, IRGlobal *gl, Repr *v, int owned)
{
	Ident *p = sp->p;
	int32_t vid = sp->vid;

	if (owned) escape_repr(st, v, st->root_init);
	if (vid >= 0 && (st->d->idents[vid].owned
			|| st->d->idents[vid].inited)) {
		Ident *vp = st->d->idents + vid;

		p->owned |= vp->owned;
		p->inited |= vp->inited;
		if (!vp->name) {
			vp->name = gl->name;
			vp->name_len = gl->len;
		}
		if (!vp->birth_line || vp->birth_line == 1)
			global_birth_from_decl(st, vp, sp->target);
	}
	p->stored = 1;
	if (owned || p->owned || p->inited) p->escaped = 1;
	if (st->d->global_value && sp->prev >= 0)
		st->d->global_value[sp->target] = vid;
}

static void global_store_null (FnState *st, GlobalStoreSpec *sp)
{
	Ident *p = sp->p;

	if (global_kill_prev(sp)) {
		global_clear_owner(p);
		p->stored = 0;
	} else {
		p->may_null = 1;
		p->stored = 1;
	}
	if (st->d->global_value) st->d->global_value[sp->target] = -1;
}

static void global_store_value (FnState *st, GlobalStoreSpec *sp, IRGlobal *gl, Repr *v)
{
	if (sp->reg < st->nn && repr_is_null(st->regs + sp->reg, st->regs, st->nn)) {
		global_store_null(st, sp);
		return;
	}
	Ident *p = sp->p;

	if (v && v->gref == sp->gid) {
		p->stored = 1;
		return;
	}
	if (v && v->gref >= 0) {
		if (st->d->global_value && (uint32_t)v->gref < st->d->ident_count)
			sp->vid = st->d->global_value[st->d->idents[v->gref].root];
		global_store_borrowed(sp);
		return;
	}
	int32_t vid = sp->vid;
	int32_t prev = sp->prev;
	uint32_t k = sp->k;

	if (vid >= 0 && (st->d->idents[vid].owned || st->d->idents[vid].inited)) {
		if (global_overwrite_kill(sp, gl)) {
			global_kill_row(st, sp->gid, sp->target, k);
			global_replace_owner(st, sp->gid, vid);
		} else if (p->owned || p->inited) {
			if (vid != prev) global_kill_prev(sp);
			global_replace_owner(st, sp->gid, vid);
		} else take_global_owner(st->d, sp->gid, v);
	} else {
		global_store_borrowed(sp);
		return;
	}
	p->stored = 1;
	if (st->d->global_value) st->d->global_value[sp->target] = vid;
}

void handle_store_global (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t gid = global_ident(st, in->target, k);

	touch_reg(st, in->src1, k);
	if (st->summary || st->in_defer_body) {
		Repr *v0 = in->src1 < st->nn ? st->regs + in->src1 : NULL;
		int32_t vid0 = v0 && v0->prov >= 0 ? v0->prov : (v0 ? v0->derived : -1);

		if (vid0 >= 0)
			escape_ident(st->d, vid0, v0 && v0->cast_loss ? ESC_WHY_CAST : ESC_WHY_NONE);
		return;
	}
	if (gid < 0 || !st->record) return;
	IRGlobal *gl = st->ir->globals + in->target;
	Ident *p = st->d->idents + gid;
	Repr *v = in->src1 < st->nn ? st->regs + in->src1 : NULL;
	int32_t vid = v && v->prov >= 0 ? v->prov : (v ? v->derived : -1);
	int owned = (v && v->gref >= 0) || (vid >= 0
			&& (st->d->idents[vid].owned || st->d->idents[vid].inited));
	int32_t prev = st->d->global_value ? st->d->global_value[in->target] : -1;
	int frozen = gl->is_extern || (gl->is_pub && !gl->is_const);
	GlobalStoreSpec sp = { .st = st, .p = p, .gid = gid, .prev = prev,
			.vid = vid, .target = in->target, .k = k, .reg = in->src1 };

	if (frozen) {
		global_store_frozen(st, &sp, gl, v, owned);
		return;
	}
	global_store_value(st, &sp, gl, v);
}
