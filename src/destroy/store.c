#include "destroy/analysis.h"
static int defer_slot_cell (FnState *st, CellRef *c, uint32_t s, int32_t src_id)
{
	IRDefer *df = st->ir->defers + st->defer_list[s];
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	uint32_t k = c->k;
	int32_t at;

	if (!df->cell_target) return 0;
	if (df->var_off != off || df->var_space != space) return 1;
	at = find_cell(st, (uint32_t)root, off, space);
	if (at < 0 || (int32_t)st->cells[at].ident != st->snap_ident[s])
		return 1;
	if (src_id == st->snap_ident[s]) return 1;
	RowSpec rs = { .id = st->snap_ident[s], .reg = (uint32_t)root,
			.cell = 1, .off = off, .point = k, .before = 1, .space = space };

	add_defer_rows(st, &rs);
	st->root_gen[df->var_reg]++;
	return 1;
}

static void defer_slot_one (FnState *st, IRInstr *in, CellRef *c, uint32_t s)
{
	IRDefer *df = st->ir->defers + st->defer_list[s];
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	uint32_t k = c->k;
	int32_t src_id = in->src2 < st->nn ? value_ident(st, in->src2) : -1;

	if (!df->smart || (int32_t)df->var_reg != root) return;
	if (st->snap_ident[s] < 0) return;
	if (defer_slot_cell(st, c, s, src_id)) return;
	if (space != 0 || off != 0) return;
	if (df->var_reg >= st->nn || st->regs[df->var_reg].prov != st->snap_ident[s])
		return;
	if (st->snap_gen[s] != st->root_gen[df->var_reg]) return;
	TypeKind tk = type_kind(type_repr(df->var_type));

	if (tk == TK_CLASS) return;
	if (!(types[df->var_type].size > 8 || type_is_struct_like(df->var_type)
			|| tk == TK_ARRAY || tk == TK_PTR))
		return;
	if (type_dyn_rank(df->var_type) > 0 || tk == TK_SLICE
			|| (src_id >= 0 && src_id != st->snap_ident[s])
			|| (in->src2 < st->nn && (st->regs[in->src2].load_root >= 0
				|| st->regs[in->src2].alias >= 0
				|| st->regs[in->src2].from_call
				|| repr_is_null(st->regs + in->src2, st->regs, st->nn)))) {
		RowSpec rs = { .id = st->snap_ident[s], .reg = (uint32_t)root,
				.cell = 1, .point = k, .before = 1 };

		add_defer_rows(st, &rs);
		st->root_gen[df->var_reg]++;
	}
}

static void defer_slot_store (FnState *st, IRInstr *in, CellRef *c)
{
	if (!st->record || (int32_t)c->root < 0) return;
	for (uint32_t s = 0; s < st->defer_n; s++)
		defer_slot_one(st, in, c, s);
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

static int32_t slice_elem_source (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	uint8_t space = c->space;
	int32_t sroot = st->regs[in->src2].load_root;
	int32_t tid = -1;
	Ident *tp;

	root = slice_elem_root(st, in, root, &space);
	if (root < 0) return -1;
	c->root = (uint32_t)root;
	c->space = space;
	if (type_kind(type_repr(st->fn->reg_types[root])) == TK_CLASS) return -1;
	if (type_kind(slice_elem_type(st, root)) != TK_CLASS) return -1;
	if (sroot >= 0 && (uint32_t)sroot < st->nn) tid = st->root_init[sroot];
	if (tid < 0) return -1;
	tp = st->d->idents + tid;
	if (!tp->inited || tp->destroy_sym == NO_SYMBOL) return -1;
	if (st->regs[in->src1].dyn_off) {
		slice_elem_dyn(st, in, root);
		return -2;
	}
	return tid;
}

static int slice_elem_copy (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	uint32_t k = c->k;
	int32_t sroot = st->regs[in->src2].load_root;
	int32_t tid = slice_elem_source(st, in, c);
	Ident *tp;
	int64_t esz;
	int64_t eoff;
	int32_t at;
	int32_t id;
	Ident *p;

	if (tid == -2) return 1;
	if (tid < 0) return 0;
	root = (int32_t)c->root;
	space = c->space;
	tp = st->d->idents + tid;
	TypeId leaf = slice_elem_type(st, root);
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
	put_cell(st, &(CellRef){ .root = (uint32_t)root, .off = eoff, .id = id, .k = k, .space = space });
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

static void store_resolve_root (FnState *st, IRInstr *in, CellRef *c)
{
	if (in->op == IR_STR_LOCAL && in->src1 < st->nn) {
		c->root = in->src1;
		c->local = 1;
	} else if (in->src1 < st->nn && st->regs[in->src1].alias != -1) {
		c->root = (uint32_t)st->regs[in->src1].alias;
		c->off += st->regs[in->src1].alias_off;
		c->local = 1;
		if (st->regs[in->src1].load_root >= 0) {
			c->root = (uint32_t)st->regs[in->src1].load_root;
			c->space = 2;
		}
	} else if (in->src1 < st->nn && is_cell_root(st, in->src1)) {
		c->root = in->src1;
	} else if (in->src1 < st->nn) {
		int64_t poff = 0;
		int32_t proot = pointee_root(st, in->src1, &poff);

		if (proot >= 0) {
			c->root = (uint32_t)proot;
			c->off += poff;
			c->space = 1;
		}
	}
	if (in->op == IR_STR_LOCAL && (int32_t)c->root >= 0 && c->root < st->nn) {
		if (in->src2 < st->nn && st->regs[in->src2].is_const) {
			st->regs[c->root].is_const = 1;
			st->regs[c->root].const_val = st->regs[in->src2].const_val;
		} else {
			st->regs[c->root].is_const = 0;
			st->regs[c->root].const_val = 0;
		}
	}
}

static int store_class_copy (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint32_t k = c->k;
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
			make_field_ident(st, &(CellRef){ .root = (uint32_t)root,
					.off = off, .k = k },
					(uint32_t)st->regs[in->src2].class_ret);
			return 1;
		}
		if (type_kind(st->fn->reg_types[root]) == TK_ARRAY) {
			make_elem_ident(st, (uint32_t)root, off,
					(uint32_t)st->regs[in->src2].class_ret, k);
			return 1;
		}
		if (type_kind(st->fn->reg_types[root]) == TK_STRUCT) {
			make_field_ident(st, &(CellRef){ .root = (uint32_t)root,
					.off = off, .k = k },
					(uint32_t)st->regs[in->src2].class_ret);
			return 1;
		}
	}
	if (in->src2 < st->nn && st->regs[in->src2].load_root >= 0
			&& slice_elem_copy(st, in, c))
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

static void store_kill_cell (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	int local = c->local;
	uint8_t space = c->space;
	uint32_t k = c->k;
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

static void store_transfer_mark (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	int32_t id = c->id;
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

static int store_whole_root (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	uint32_t k = c->k;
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

static void store_class_copy_done (FnState *st, IRInstr *in, int32_t root,
		int64_t off, uint8_t space)
{
	int32_t cid = -1;
	uint8_t cspace = space;
	int32_t at = root >= 0 ? find_cell(st, (uint32_t)root, off, space) : -1;

	if (at < 0 && root >= 0) {
		at = find_cell(st, (uint32_t)root, off, 0);
		cspace = 0;
	}
	if (at >= 0) cid = (int32_t)st->cells[at].ident;
	CellRef cref = { .root = (uint32_t)root, .id = cid, .off = off, .space = cspace };

	store_transfer_mark(st, in, &cref);
}

static void handle_store_value (FnState *st, IRInstr *in, CellRef *cref,
		int32_t root, int64_t off);

void handle_store (FnState *st, IRInstr *in, uint32_t k)
{
	int64_t off = in->imm64;
	int32_t root = -1;
	uint8_t space = 0;

	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	CellRef cref = { .root = (uint32_t)root, .off = off, .k = k };

	store_resolve_root(st, in, &cref);
	root = (int32_t)cref.root;
	off = cref.off;
	space = cref.space;
	if (root >= 0) touch_root(st, (uint32_t)root, k);
	defer_slot_store(st, in, &cref);
	if (store_class_copy(st, in, &cref)) {
		store_class_copy_done(st, in, root, off, space);
		return;
	}
	if (store_whole_root(st, in, &cref))
		store_reassign_root(st, root, k);
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
	store_sret(st, in, root, off);
	handle_store_value(st, in, &cref, root, off);
}

static void handle_store_value (FnState *st, IRInstr *in, CellRef *cref,
		int32_t root, int64_t off)
{
	uint32_t k = cref->k;
	int32_t id = store_value_id(st, in);

	if (id >= 0 && root < 0 && dyn_mark(st, in->src1, id, k)) return;
	if (id >= 0 && store_through_loaded(st, in, root, off)) {
		st->d->idents[id].escaped = 1;
		touch_ident(st, id, k);
		return;
	}
	if (id >= 0) {
		cref->id = id;
		cref->reg = in->src2;
		handle_store_ident(st, cref);
		if (st->d->idents[id].escaped && !st->d->idents[id].escape_why
				&& store_cast_loss(st, in, root))
			st->d->idents[id].escape_why = ESC_WHY_CAST;
		store_transfer_mark(st, in, cref);
		return;
	}
	store_kill_cell(st, in, cref);
	handle_store_copy(st, in, k, root, off);
	if (root >= 0) {
		int32_t at = find_cell(st, (uint32_t)root, off, 0);
		int32_t cid = at >= 0 ? (int32_t)st->cells[at].ident : -1;

		cref->id = cid;
		cref->space = 0;
		store_transfer_mark(st, in, cref);
	}
}

void handle_misc (FnState *st, IRInstr *in, uint32_t k)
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

void handle_rethi (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (in->dst < st->nn) st->regs[in->dst].from_call = 1;
	if (in->dst < st->nn && st->last_ret_class >= 0)
		st->regs[in->dst].class_ret = st->last_ret_class;
}

