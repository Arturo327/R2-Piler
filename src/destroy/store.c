#include "destroy/analysis.h"
static void defer_slot_cell (FnState *st, CellRef *c, uint32_t s, int32_t src_id)
{
	IRDefer *df = st->ir->defers + st->defer_list[s];
	uint32_t root = c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	uint32_t k = c->k;
	uint32_t tr;
	int64_t toff;
	uint8_t tsp;

	if (!df->smart || st->snap_ident[s] < 0) return;
	defer_cell_loc(st, df, &tr, &toff, &tsp);
	if (tr != root || toff != off || tsp != space) return;
	int32_t at = find_cell(st, root, off, space);

	if (at < 0 || (int32_t)st->cells[at].ident != st->snap_ident[s]) return;
	if (src_id == st->snap_ident[s]) return;
	RowSpec rs = { .id = st->snap_ident[s], .reg = root,
			.cell = 1, .off = off, .point = k, .before = 1, .space = space };

	add_defer_rows(st, &rs, NULL);
	st->root_gen[df->var_reg]++;
}

static void defer_slot_one (FnState *st, IRInstr *in, CellRef *c, uint32_t s)
{
	IRDefer *df = st->ir->defers + st->defer_list[s];
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	uint32_t k = c->k;
	int32_t src_id = in->src2 < st->nn ? value_ident(st, in->src2) : -1;

	if (!df->smart) return;
	if (st->snap_ident[s] < 0) return;
	if (df->cell_target) {
		defer_slot_cell(st, c, s, src_id);
		return;
	}
	if ((int32_t)df->var_reg != root) return;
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

		add_defer_rows(st, &rs, NULL);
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
	TypeId t = cell_root_type(st, (uint32_t)root);

	if (type_kind(t) == TK_SLICE || type_kind(t) == TK_PTR
			|| type_kind(t) == TK_ARRAY)
		return type_repr(types[t].base);
	return t;
}

static TypeId slice_field_type (FnState *st, int32_t root, int64_t off)
{
	TypeId t = cell_root_type(st, (uint32_t)root);

	if (type_kind(t) != TK_STRUCT && type_kind(t) != TK_CLASS)
		return slice_elem_type(st, root);
	TypeId ft = field_type_at(st, (uint32_t)root, off);

	return ft == TYPE_ERROR ? t : type_repr(ft);
}

static int32_t slice_elem_root (FnState *st, IRInstr *in, int32_t root, uint8_t *space)
{
	if (root >= 0) return root;
	uint32_t reg = in->src1;

	for (uint32_t hop = 0; hop < 8 && reg < st->nn; hop++) {
		Repr *a = st->regs + reg;

		if (a->load_root >= 0) {
			*space = 2;
			return (int32_t)slice_canon_root(st, (uint32_t)a->load_root);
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

	root = slice_elem_root(st, in, root, &space);
	if (root < 0) return -1;
	c->root = (uint32_t)root;
	c->space = space;
	if (type_kind(type_repr(st->fn->reg_types[root])) == TK_CLASS) return -1;
	if (type_kind(slice_field_type(st, root, c->off)) != TK_CLASS) return -1;
	if (sroot >= 0 && (uint32_t)sroot < st->nn) tid = st->root_init[sroot];
	if (tid < 0 && sroot >= 0 && (uint32_t)sroot < st->nn) {
		int64_t soff = st->regs[in->src2].load_off;
		int32_t at = find_cell(st, (uint32_t)sroot, soff, 0);

		if (at < 0) at = find_cell(st, (uint32_t)sroot, soff, 1);
		if (at >= 0) tid = (int32_t)st->cells[at].ident;
	}
	if (tid < 0) return -1;
	Ident *tp = st->d->idents + tid;
	if (!tp->inited || tp->destroy_sym == NO_SYMBOL) return -1;
	if (st->regs[in->src1].dyn_off) {
		slice_elem_dyn(st, in, root);
		tp->escaped = 1;
		tp->returned = 1;
		return -2;
	}
	return tid;
}

typedef struct SliceCopy {
	int32_t root;
	int64_t off;
	int64_t eoff;
	uint32_t k;
	int32_t sroot;
	uint8_t space;
	TypeId leaf;
	Ident *tp;
	int32_t tid;
} SliceCopy;

static void slice_elem_finish (FnState *st, SliceCopy *cp, int32_t id)
{
	Ident *p = st->d->idents + id;
	CellRef cell = { .root = (uint32_t)cp->root, .off = cp->eoff, .id = id };
	uint16_t nlen = 0;

	p->owned = 1;
	p->inited = 1;
	p->escaped = 0;
	p->released = 0;
	p->dropped = 0;
	p->returned = 0;
	p->destroy_sym = construct_sym(st->d, cp->leaf, cp->tp->destroy_sym);
	set_alias_of(st, id, cp->tid);
	p->alias_gen = cp->sroot >= 0 && (uint32_t)cp->sroot < st->nn
			? st->root_gen[cp->sroot] : 0;
	p->cell_type = cp->leaf;
	cell.k = cp->k;
	cell.space = cp->space;
	put_cell(st, &cell);
	int32_t at = find_cell(st, (uint32_t)cp->root, cp->eoff, cp->space);

	if (at >= 0) st->cells[at].src_root = (uint32_t)cp->sroot;
	if (type_kind(type_repr(cp->leaf)) == TK_CLASS) {
		TypeId rt = cell_root_type(st, (uint32_t)cp->root);
		TypeKind rk = type_kind(type_repr(rt));

		if (rk == TK_CLASS || rk == TK_STRUCT)
			field_link(st, id, (uint32_t)cp->root, cp->eoff, cp->space, cp->leaf);
	}
	touch_ident(st, id, cp->k);
	if (!local_name(st, (uint32_t)cp->sroot, &nlen)) {
		cp->tp->escaped = 1;
		cp->tp->returned = 1;
	}
}

static int slice_elem_install (FnState *st, SliceCopy *cp)
{
	int32_t at = find_cell(st, (uint32_t)cp->root, cp->eoff, cp->space);

	if (at >= 0 && (int32_t)st->cells[at].src_root == cp->sroot
			&& st->cells[at].birth == cp->k) {
		st->cells[at].use_k = cp->k;
		touch_ident(st, (int32_t)st->cells[at].ident, cp->k);
		return 1;
	}
	int32_t id = cp->k < st->count ? st->root_site[cp->k] : -1;

	if (at >= 0 && (int32_t)st->cells[at].ident != id)
		kill_cell(st, (uint32_t)cp->root, cp->eoff, cp->k, cp->space);
	if (id < 0) {
		id = new_ident(st, IDENT_STACK, cp->k, (uint32_t)cp->root);
		if (id < 0) return 1;
		if (cp->k < st->count) st->root_site[cp->k] = id;
	}
	slice_elem_finish(st, cp, id);
	return 1;
}

static int slice_elem_copy (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t tid = slice_elem_source(st, in, c);

	if (tid == -2) return 1;
	if (tid < 0) return 0;
	SliceCopy cp;

	cp.root = (int32_t)c->root;
	cp.space = c->space;
	cp.k = c->k;
	cp.sroot = st->regs[in->src2].load_root;
	cp.tid = tid;
	cp.tp = st->d->idents + tid;
	cp.eoff = c->off - st->regs[in->src2].load_off;
	cp.leaf = slice_field_type(st, cp.root, cp.eoff);
	int64_t esz = types[cp.leaf].size;

	if (!esz || cp.eoff < 0 || cp.eoff % esz) return 0;
	return slice_elem_install(st, &cp);
}

static void store_resolve_root (FnState *st, IRInstr *in, CellRef *c)
{
	resolve_cell_root(st, in, c, 1);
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

static int32_t array_root_of (FnState *st, uint32_t reg)
{
	for (int hop = 0; hop < 8 && reg < st->nn; hop++) {
		Repr *r = st->regs + reg;

		if (type_kind(type_repr(st->fn->reg_types[reg])) == TK_ARRAY)
			return (int32_t)reg;
		if (r->alias >= 0 && (uint32_t)r->alias < st->nn)
			reg = (uint32_t)r->alias;
		else if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn)
			reg = (uint32_t)r->load_root;
		else if (r->origin >= 0 && (uint32_t)r->origin != reg)
			reg = (uint32_t)r->origin;
		else break;
	}
	return -1;
}

static void dyn_slot_kill_prev (FnState *st, IRInstr *in, uint32_t root_enc, int32_t id, uint32_t k);
static int32_t dyn_slot_root (FnState *st, IRInstr *in, int32_t root);

static int store_dyn_class_copy (FnState *st, IRInstr *in, CellRef *c)
{
	if (in->src1 >= st->nn || in->src2 >= st->nn
			|| !st->regs[in->src1].dyn_off) return 0;
	int32_t tid = -1;
	int32_t aroot = array_root_of(st, in->src1);

	if (aroot < 0) return 0;
	if (st->regs[in->src2].load_root >= 0)
		tid = st->root_init[st->regs[in->src2].load_root];
	if (tid < 0) tid = value_ident(st, in->src2);
	if (tid < 0) return 0;
	Ident *tp = st->d->idents + tid;
	if (!tp->inited || tp->destroy_sym == NO_SYMBOL) return 0;
	if (dyn_mark_class(st, aroot, tid, c->k)) return 1;
	if (st->record
			&& type_kind(type_flat_element(st->fn->reg_types[aroot])) == TK_PTR) {
		int32_t root = dyn_slot_root(st, in, aroot);

		if (root >= 0)
			dyn_slot_kill_prev(st, in, slice_canon_root(st, (uint32_t)root), tid, c->k);
	}
	escape_ident(st->d, tid, ESC_WHY_DYNIDX);
	tp->returned = 1;
	return 1;
}

static void consume_pre_head (FnState *st, uint32_t src_reg, int32_t id)
{
	if (src_reg >= st->nn || id < 0) return;
	int32_t head = st->regs[src_reg].pre_head;

	if (head < 0) return;
	Ident *p = st->d->idents + id;
	int32_t tail = head;

	while (st->d->pre_releases[tail].next >= 0)
		tail = st->d->pre_releases[tail].next;
	st->d->pre_releases[tail].next = p->pre_release;
	p->pre_release = head;
	st->regs[src_reg].pre_head = -1;
}

static int store_class_ret_field (FnState *st, IRInstr *in, int32_t root, int64_t off, uint32_t k)
{
	TypeId ft = field_type_at(st, (uint32_t)root, off);

	if (ft == TYPE_ERROR || type_kind(type_repr(ft)) != TK_CLASS) return 1;
	uint32_t fsym = class_sym_of(st->d, ft);

	if (fsym == NO_SYMBOL) return 1;
	if (param_slot_of(st, (uint32_t)root) >= 0 && !st->summary) return 1;
	int32_t at = find_cell(st, (uint32_t)root, off, 0);

	if (at >= 0) kill_cell(st, (uint32_t)root, off, k, 0);
	field_forget(st, (uint32_t)root, off);
	CellRef fc = { .root = (uint32_t)root, .off = off, .k = k };

	make_field_ident(st, &fc, fsym);
	consume_pre_head(st, in->src2, fc.id);
	return 1;
}

static void store_class_ret_struct (FnState *st, IRInstr *in, int32_t root, int64_t off, uint32_t k)
{
	int32_t at = find_cell(st, (uint32_t)root, off, 0);

	if (at >= 0) kill_cell(st, (uint32_t)root, off, k, 0);
	field_forget(st, (uint32_t)root, off);
	CellRef fc = { .root = (uint32_t)root, .off = off, .k = k };

	make_field_ident(st, &fc, (uint32_t)st->regs[in->src2].class_ret);
	consume_pre_head(st, in->src2, fc.id);
}

static int class_ret_is_root (FnState *st, int32_t root, uint32_t sym)
{
	TypeId rt = type_repr(st->fn->reg_types[root]);
	TypeId owner;
	uint32_t off = 0;

	if (sym >= st->ir->symtab->count) return 0;
	owner = (TypeId)st->ir->symtab->symbols[sym].owner;
	return type_class_offset(rt, owner, &off) && off == 0;
}

static int store_class_ret (FnState *st, IRInstr *in, int32_t root, int64_t off, uint32_t k)
{
	if (!(in->src2 < st->nn && st->regs[in->src2].class_ret >= 0 && root >= 0)) return 0;
	if (st->regs[in->src2].prov >= 0)
		st->d->idents[st->regs[in->src2].prov].escaped = 1;
	TypeKind rk = type_kind(st->fn->reg_types[root]);

	if (rk == TK_CLASS && off == 0 && class_ret_is_root(st, root, (uint32_t)st->regs[in->src2].class_ret)) {
		root_stack_ident(st, (uint32_t)root, (uint32_t)st->regs[in->src2].class_ret, k);
		consume_pre_head(st, in->src2, st->root_init[root]);
		return 1;
	}
	if (rk == TK_CLASS) return store_class_ret_field(st, in, root, off, k);
	if (rk == TK_ARRAY) {
		make_elem_ident(st, (uint32_t)root, off, (uint32_t)st->regs[in->src2].class_ret, k);
		int32_t at = find_cell(st, (uint32_t)root, off, 0);

		if (at >= 0) consume_pre_head(st, in->src2, (int32_t)st->cells[at].ident);
		return 1;
	}
	if (rk == TK_STRUCT) store_class_ret_struct(st, in, root, off, k);
	return rk == TK_STRUCT;
}

static int store_class_copy (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint32_t k = c->k;

	if (store_dyn_class_copy(st, in, c)) return 1;
	if (store_class_ret(st, in, root, off, k)) return 1;
	if (in->src2 < st->nn && st->regs[in->src2].load_root >= 0
			&& slice_elem_copy(st, in, c))
		return 1;
	return 0;
}

static void store_reassign_root (FnState *st, int32_t root, uint32_t k)
{
	if (root < 0) return;
	if (st->record) kill_grown_cells(st, root, k);
	if (st->root_init[root] < 0) return;
	int32_t old = st->root_init[root];
	Ident *op = st->d->idents + old;

	if (st->record && !op->dropped && !op->escaped
			&& !alias_exit_pending(st, old, k)) {
		RowSpec dth = {
			.id = old, .reg = (uint32_t)root, .off = 0, .use_k = k, .point = k,
			.cell = 0, .before = 1, .owns = 1, .space = 0, .force = 0
		};

		op->exit_scheduled = 1;
		add_insert(st, &dth);
	}
	st->root_gen[root]++;
}

static int32_t sret_whole_snap (FnState *st, IRInstr *in)
{
	int32_t did = defer_return_snap(st, in->src2);

	if (did >= 0 || !(in->src2 < st->nn)) return did;
	Repr *src = st->regs + in->src2;
	if (src->load_root < 0 || src->load_off != 0) return -1;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (df->smart && !df->cell_target && st->snap_ident[s] >= 0
				&& (int32_t)df->var_reg == src->load_root)
			return (int32_t)st->snap_ident[s];
	}
	return -1;
}

static void ret_elem_add (FnState *st, uint32_t slot, int64_t off,
		TypeId type, uint32_t destroy, const char *release)
{
	SummaryState *sum = &st->sum;
	uint32_t pos = 0;

	while (pos < sum->relem_n) {
		if (sum->relem_slot[pos] == slot && sum->relem_off[pos] == off) {
			sum->relem_destroy[pos] = destroy;
			sum->relem_release[pos] = release;
			return;
		}
		if (sum->relem_slot[pos] > slot
				|| (sum->relem_slot[pos] == slot && sum->relem_off[pos] < off))
			break;
		pos++;
	}
	if (sum->relem_n >= FIELD_REC_CAP) return;
	if (pos < sum->relem_n) {
		memmove(sum->relem_slot + pos + 1, sum->relem_slot + pos,
				sum->relem_n - pos);
		memmove(sum->relem_off + pos + 1, sum->relem_off + pos,
				sizeof(int64_t) * (sum->relem_n - pos));
		memmove(sum->relem_type + pos + 1, sum->relem_type + pos,
				sizeof(TypeId) * (sum->relem_n - pos));
		memmove(sum->relem_destroy + pos + 1, sum->relem_destroy + pos,
				sizeof(uint32_t) * (sum->relem_n - pos));
		memmove(sum->relem_release + pos + 1, sum->relem_release + pos,
				sizeof(char *) * (sum->relem_n - pos));
	}
	sum->relem_slot[pos] = (uint8_t)slot;
	sum->relem_off[pos] = off;
	sum->relem_type[pos] = type;
	sum->relem_destroy[pos] = destroy;
	sum->relem_release[pos] = release;
	sum->relem_n++;
}

static void ret_collect_slice_elems (FnState *st, uint32_t slot, int32_t rid,
		uint32_t src_reg)
{
	TypeId rt = fn_ret_type_at(st->ir, st->fn, slot);
	Ident *sp;
	uint32_t root;

	if (type_kind(type_repr(rt)) != TK_SLICE) return;
	if (rid < 0 || (uint32_t)rid >= st->d->ident_count) return;
	sp = st->d->idents + rid;
	if (!sp->owned || sp->borrowed || sp->released || sp->dropped) return;
	root = sp->root;
	if (src_reg < st->nn && st->regs[src_reg].load_root >= 0)
		root = (uint32_t)st->regs[src_reg].load_root;
	for (uint32_t c = 0; c < st->ncell; c++) {
		Cell *cell = st->cells + c;
		Ident *p;

		if (cell->dead || cell->space != 2 || cell->root != root) continue;
		if (cell->ident >= st->d->ident_count) continue;
		p = st->d->idents + cell->ident;
		if (!p->inited || p->destroy_sym == NO_SYMBOL
				|| p->released || p->dropped) continue;
		if (type_kind(type_repr(p->cell_type)) != TK_CLASS) continue;
		ret_elem_add(st, slot, cell->off, type_repr(p->cell_type),
				p->destroy_sym, p->release_sym);
	}
}

static void store_sret (FnState *st, IRInstr *in, int32_t root, int64_t off)
{
	if (!(root == ALIAS_SRET && in->src2 < st->nn)) return;
	if (st->summary) {
		int32_t rid = value_ident(st, in->src2);
		int32_t did = sret_whole_snap(st, in);

		if (did >= 0) rid = did;
		for (uint32_t i = 0; i < st->sum.ret_n; i++) {
			if ((int64_t)st->sum.ret_offs[i] != off) continue;
			int32_t pid = cell_at_value(st, in->src2);
			if (rid >= 0) ret_track(st, i, rid, did >= 0 && rid == did);
			int32_t sr = rid;
			if (sr < 0 && st->regs[in->src2].load_root >= 0)
				sr = st->root_init[st->regs[in->src2].load_root];
			if (sr >= 0) ret_collect_slice_elems(st, i, sr, in->src2);
			if (rid >= 0 && st->sum.ret_borrowed
					&& st->d->idents[rid].borrowed)
				st->sum.ret_borrowed[i] = 1;
			if (pid >= 0) ret_track_pointee(st, i, pid);
			if (st->sum.ret_may_null && repr_is_null(st->regs + in->src2, st->regs, st->nn))
				st->sum.ret_may_null[i] = 1;
		}
	} else if (st->regs[in->src2].load_root >= 0
			&& st->root_init[st->regs[in->src2].load_root] >= 0) {
		int32_t did = defer_snap_by_root(st, st->regs[in->src2].load_root);

		st->d->idents[st->root_init[st->regs[in->src2].load_root]].escaped = 1;
		if (did >= 0) st->d->idents[did].escaped = 1;
	}
	{
		int32_t did = sret_whole_snap(st, in);

		if (did >= 0) st->d->idents[did].escaped = 1;
	}
}

static int32_t store_value_id (FnState *st, IRInstr *in, uint32_t k)
{
	int32_t id = value_ident(st, in->src2);

	if (id < 0 && in->src2 < st->nn && st->regs[in->src2].load_root >= 0) {
		int dst_glob = 0;

		if (in->src1 < st->nn) {
			dst_glob = st->regs[in->src1].gref >= 0 || st->regs[in->src1].addr_global;
			int32_t di = dst_glob ? -1 : last_def_before(st, in->src1, k);

			if (di >= 0 && st->ir->instrs[st->start + di].op == IR_ADDR_GLOBAL)
				dst_glob = 1;
		}
		int32_t lr = st->regs[in->src2].load_root;
		TypeId rt = type_repr(st->fn->reg_types[in->src2]);
		TypeKind rk = type_kind(rt);

		if (!(type_is_aggregate(rt) || rk == TK_PTR || rk == TK_FN)
				&& !dst_glob && (uint32_t)lr < st->nn
				&& type_kind(type_repr(st->fn->reg_types[lr])) == TK_CLASS)
			return id;
		int32_t at = find_cell(st, (uint32_t)lr, st->regs[in->src2].load_off, 0);

		if (at >= 0) id = (int32_t)st->cells[at].ident;
	}
	return id;
}

static int store_through_loaded (FnState *st, IRInstr *in, int32_t root, int64_t off)
{
	if (root < 0 || !(in->src1 < st->nn) || (uint32_t)root >= st->nn) return 0;
	if (st->regs[root].addr_global) return 0;
	if (type_kind(st->fn->reg_types[root]) != TK_PTR) return 0;
	return st->regs[in->src1].load_root == root
			&& st->regs[in->src1].load_off == off;
}

static TypeId cell_value_type (FnState *st, uint32_t root, int64_t off)
{
	TypeId rt = type_repr(st->fn->reg_types[root]);

	if (type_kind(rt) == TK_STRUCT || type_kind(rt) == TK_CLASS) {
		TypeId ft = field_type_at(st, root, off);
		return ft == TYPE_ERROR ? TYPE_ERROR : type_repr(ft);
	}
	if (type_kind(rt) == TK_ARRAY || type_kind(rt) == TK_SLICE
			|| type_kind(rt) == TK_PTR)
		return slice_elem_type(st, root);
	return TYPE_ERROR;
}

static int32_t src_class_copy_id (FnState *st, IRInstr *in)
{
	if (in->src2 >= st->nn) return -1;
	Repr *sr = st->regs + in->src2;

	if (sr->load_root >= 0 && (uint32_t)sr->load_root < st->nn
			&& st->root_init[sr->load_root] >= 0)
		return st->root_init[sr->load_root];
	int32_t sid = value_ident(st, in->src2);

	if (sid >= 0 && st->d->idents[sid].kind == IDENT_STACK
			&& st->d->idents[sid].inited
			&& st->d->idents[sid].destroy_sym != NO_SYMBOL)
		return sid;
	return -1;
}

static int store_inner_class_write (FnState *st, IRInstr *in, CellRef *c, int32_t *out_id)
{
	if (c->root == NO_REG || c->space == 1) return 0;
	int32_t at = find_cell(st, c->root, c->off, c->space);

	if (at < 0) return 0;
	int32_t cid = (int32_t)st->cells[at].ident;
	Ident *p = st->d->idents + cid;

	if (p->kind != IDENT_STACK || !p->inited || p->destroy_sym == NO_SYMBOL)
		return 0;
	TypeId ct = cell_value_type(st, c->root, c->off);

	if (ct == TYPE_ERROR || type_kind(ct) != TK_CLASS) return 0;
	int32_t sid = src_class_copy_id(st, in);

	if (sid >= 0) {
		Ident *sp = st->d->idents + sid;

		if (sp->inited && sp->destroy_sym != NO_SYMBOL) return 0;
	}
	*out_id = cid;
	return 1;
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

			if (slot >= 0 && st->sum.param_pointee_ids[slot] >= 0)
				st->sum.param_pointee_ids[slot] = -2;
		}
	} else if (!through && root >= 0 && cell_space(st, (uint32_t)root, local)) {
		kill_cell(st, (uint32_t)root, off, k, 0);
	}
	if (root >= 0 && !(in->src2 < st->nn
			&& repr_is_null(st->regs + in->src2, st->regs, st->nn)))
		dyn_taint(st, root);
}

static int32_t src_param_slot (FnState *st, IRInstr *in)
{
	uint32_t reg = in->src2;

	if (reg >= st->nn) return -1;
	int32_t slot = param_slot_of(st, reg);

	if (reg != st->fn->sret && slot >= 0) return slot;
	Repr *r = st->regs + reg;

	if (r->load_root >= 0) {
		int32_t at = find_cell(st, (uint32_t)r->load_root, r->load_off, 0);

		if (at >= 0 && st->cells[at].borrowed_slot >= 0)
			return st->cells[at].borrowed_slot;
	}
	if (r->origin >= 0 && (uint32_t)r->origin != reg
			&& (uint32_t)r->origin != st->fn->sret) {
		int32_t slot2 = param_slot_of(st, (uint32_t)r->origin);

		if (slot2 >= 0) return slot2;
	}
	for (int hop = 0, j = r->prov; hop < 64 && j >= 0; hop++) {
		Ident *p = st->d->idents + j;

		if ((int32_t)p->root != (int32_t)st->fn->sret) {
			slot = param_slot_of(st, p->root);
			if (slot >= 0) return slot;
		}
		j = p->alias_of;
	}
	return -1;
}

static int store_hits_global (FnState *st, uint32_t root, uint32_t addr_reg)
{
	uint32_t cur = addr_reg;

	for (int hop = 0; hop < 8; hop++) {
		if (cur >= st->nn) break;
		if (st->regs[cur].gref >= 0) return 1;
		if (st->regs[cur].origin >= 0 && (uint32_t)st->regs[cur].origin != cur) {
			cur = (uint32_t)st->regs[cur].origin;
			continue;
		}
		if (st->regs[cur].load_root >= 0
				&& (uint32_t)st->regs[cur].load_root != cur) {
			cur = (uint32_t)st->regs[cur].load_root;
			continue;
		}
		break;
	}
	if (root < st->nn && st->regs[root].gref >= 0) return 1;
	return 0;
}

static void mark_param_derived (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t pslot = src_param_slot(st, in);

	if (pslot < 0) return;
	int32_t dat = find_cell(st, c->root, c->off, c->space);

	if (dat >= 0) {
		st->cells[dat].borrowed = 1;
		st->cells[dat].borrowed_slot = pslot;
	}
	if (c->id >= 0) st->d->idents[c->id].borrowed = 1;
	if (c->root < st->nn && st->root_init[c->root] >= 0)
		st->d->idents[st->root_init[c->root]].borrowed = 1;
	if (c->root < st->nn) st->regs[c->root].origin = in->src2;
}

static int reg_is_slice_addr (FnState *st, uint32_t reg)
{
	if (reg >= st->nn) return 0;
	if (st->regs[reg].addr_global && st->regs[reg].gref >= 0) {
		int32_t gref = st->regs[reg].gref;

		if ((uint32_t)gref >= st->d->ident_count) return 0;
		uint32_t gi = st->d->idents[gref].root;

		if (gi >= st->ir->global_count) return 0;
		return type_kind(type_repr(st->ir->globals[gi].type)) == TK_SLICE;
	}
	TypeId t = type_repr(st->fn->reg_types[reg]);

	if (type_kind(t) == TK_SLICE) return 1;
	if (type_kind(t) != TK_PTR) return 0;
	return type_kind(type_repr(types[t].base)) == TK_SLICE;
}

static int32_t store_global_id (FnState *st, uint32_t reg, uint32_t k)
{
	uint32_t cur = reg;

	for (int hop = 0; hop < 8; hop++) {
		if (cur >= st->nn) break;
		Repr *r = st->regs + cur;

		if (r->gref >= 0) {
			int32_t di = last_def_before(st, cur, k);

			if (di >= 0 && st->ir->instrs[st->start + di].op == IR_ADDR_GLOBAL) return r->gref;
			return -1;
		}
		if (r->origin >= 0 && (uint32_t)r->origin != cur) {
			cur = (uint32_t)r->origin;
			continue;
		}
		if (r->alias >= 0 && (uint32_t)r->alias < st->nn
				&& (uint32_t)r->alias != cur) {
			cur = (uint32_t)r->alias;
			continue;
		}
		if (r->load_root >= 0 && (uint32_t)r->load_root != cur
				&& reg_is_slice_addr(st, (uint32_t)r->load_root)) {
			cur = (uint32_t)r->load_root;
			continue;
		}
		break;
	}
	return -1;
}

static int dyn_mul_key (FnState *st, uint32_t mulreg, uint32_t k, uint32_t *kreg, uint32_t *kdef)
{
	int32_t di = last_def_before(st, mulreg, k);

	if (di < 0) return 0;
	IRInstr *mi = st->ir->instrs + st->start + (uint32_t)di;
	uint32_t idx = NO_REG;
	uint32_t other = NO_REG;

	if (mi->src1 < st->nn && st->regs[mi->src1].is_const) { other = mi->src1; idx = mi->src2; }
	else if (mi->src2 < st->nn && st->regs[mi->src2].is_const) { other = mi->src2; idx = mi->src1; }
	else return 0;
	if (!(idx < st->nn) || other >= st->nn) return 0;
	Repr *r = st->regs + idx;

	if (r->load_root >= 0) {
		*kreg = (uint32_t)r->load_root;
		*kdef = (uint32_t)(r->load_off + 1) ^ 0x9e3779b9u;
	} else if (r->gref >= 0) {
		*kreg = ~(uint32_t)r->gref;
		*kdef = DYN_KEY_GLOBAL;
	} else {
		*kreg = idx;
		*kdef = (uint32_t)(last_def_before(st, idx, k) + 1);
	}
	return 1;
}

static int dyn_idx_key (FnState *st, IRInstr *in, uint32_t k, uint32_t *kreg, uint32_t *kdef)
{
	if (!(in->src1 < st->nn) || !st->regs[in->src1].dyn_off) return 0;
	int32_t di = last_def_before(st, in->src1, k);

	if (di < 0) return 0;
	IRInstr *ai = st->ir->instrs + st->start + (uint32_t)di;

	if (ai->op == IR_MUL) return dyn_mul_key(st, in->src1, k, kreg, kdef);
	if (ai->op != IR_ADD && ai->op != IR_SUB) return 0;
	int32_t d1 = last_def_before(st, ai->src1, k);
	int32_t d2 = last_def_before(st, ai->src2, k);

	if (d1 >= 0 && st->ir->instrs[st->start + (uint32_t)d1].op == IR_MUL)
		return dyn_mul_key(st, ai->src1, k, kreg, kdef);
	if (d2 >= 0 && st->ir->instrs[st->start + (uint32_t)d2].op == IR_MUL)
		return dyn_mul_key(st, ai->src2, k, kreg, kdef);
	return 0;
}

static int32_t dyn_slot_root (FnState *st, IRInstr *in, int32_t root)
{
	int32_t croot = root;
	uint32_t reg = in->src1;

	for (uint32_t hop = 0; hop < 8 && reg < st->nn; hop++) {
		Repr *a = st->regs + reg;

		if (a->load_root >= 0) {
			croot = a->load_root;
			reg = (uint32_t)a->load_root;
		} else if (a->origin >= 0 && (uint32_t)a->origin != reg) reg = (uint32_t)a->origin;
		else break;
	}
	return croot;
}

static int dyn_slot_find (FnState *st, DynKey *key)
{
	for (uint32_t i = 0; i < st->dyn_slot_n; i++)
		if (st->dyn_slots[i].root == key->root
				&& st->dyn_slots[i].key_reg == key->key_reg
				&& st->dyn_slots[i].key_def == key->key_def)
			return (int)i;
	return -1;
}

static void dyn_slot_remove (FnState *st, uint32_t at)
{
	st->dyn_slots[at] = st->dyn_slots[st->dyn_slot_n - 1];
	st->dyn_slot_n--;
}

static int dyn_killable (FnState *st, int32_t id)
{
	if (id < 0 || (uint32_t)id >= st->d->ident_count) return 0;
	Ident *p = st->d->idents + id;

	return p->kind == IDENT_HEAP && p->owned && !p->borrowed && !p->released
		&& !p->dropped && !p->exit_scheduled
		&& (p->destroy_sym != NO_SYMBOL || p->release_sym);
}

static int dyn_prev_held (FnState *st, int32_t id, uint32_t k)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (st->regs[r].dead) continue;
		if (st->regs[r].prov != id && st->regs[r].derived != id) continue;
		if (reg_used_after(st, r, k)) return 1;
		if (st->block_of && k < st->count && reg_live_out(st, st->block_of[k], r)) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	return 0;
}

static void kill_clear_escape (Destroyer *d, int32_t id)
{
	if (id < 0 || (uint32_t)id >= d->ident_count) return;
	Ident *p = d->idents + id;

	p->escaped = 0;
	p->escape_why = ESC_WHY_NONE;
	p->returned = 0;
	p->warned = 0;
}

static void dyn_emit_kill (FnState *st, int32_t prev, uint32_t addr, TypeId vt, uint32_t k)
{
	Destroyer *d = st->d;

	if (d->insert_count >= d->insert_cap) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = k;
	ins->ident = (uint32_t)prev;
	ins->reg = d->idents[prev].root;
	ins->birth = d->idents[prev].birth;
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
	ins->defer = NO_DEFER;
	ins->snap_destroy = NO_SYMBOL;
	ins->snap_release = NULL;
	ins->dyn_kill = 1;
	ins->dyn_reg = addr;
	ins->dyn_type = vt;
	ins->guard = 0;
	ins->fields_only = 0;
	ins->pre_only = 0;
	ins->capture = 0;
	ins->arm_write = 0;
	ins->pre_idx = 0;
	ins->arm_global = 0;
	ins->arm_idx = 0;
	d->idents[prev].exit_scheduled = 1;
	destroy_mark_dead(st, prev);
	kill_clear_escape(d, prev);
}

static void dyn_slot_update (FnState *st, DynKey *key, int32_t id, uint32_t k)
{
	int at = dyn_slot_find(st, key);

	if (at >= 0) {
		if (dyn_killable(st, id)) {
			st->dyn_slots[at].ident = id;
			st->dyn_slots[at].birth = k;
		} else dyn_slot_remove(st, (uint32_t)at);
		return;
	}
	if (!dyn_killable(st, id) || st->dyn_slot_n >= DYN_SLOT_CAP) return;
	st->dyn_slots[st->dyn_slot_n++] = (DynSlot){ .root = key->root, .key_reg = key->key_reg,
			.key_def = key->key_def, .birth = k, .ident = id, .type = TYPE_VOID };
}

static int dyn_call_writes_global (FnState *st, IRInstr *in, uint32_t g)
{
	if (in->op == IR_CALL_IND) return 1;
	if (in->target >= st->ir->fn_count) return 1;
	IRFn *fn = st->ir->fns + in->target;
	if (fn->is_extern)
		return in->target != st->ir->alloc_fn && in->target != st->ir->dealloc_fn;
	for (uint32_t at = fn->start; at < fn->start + fn->count; at++) {
		IRInstr *ci = st->ir->instrs + at;

		if (ci->op == IR_STR_GLOBAL && ci->target == g) return 1;
		if (ci->op == IR_CALL || ci->op == IR_CALL_IND) return 1;
	}
	return 0;
}

static int dyn_scan_invalid (FnState *st, uint32_t from, uint32_t k, uint32_t g)
{
	for (uint32_t at = from + 1; at < k; at++) {
		IRInstr *in = st->ir->instrs + st->start + at;

		if (in->op == IR_STR_GLOBAL && in->target == g) return 1;
		if ((in->op == IR_CALL || in->op == IR_CALL_IND)
				&& dyn_call_writes_global(st, in, g))
			return 1;
	}
	return 0;
}

static void dyn_slot_kill_prev (FnState *st, IRInstr *in, uint32_t root_enc, int32_t id, uint32_t k)
{
	uint32_t kreg = NO_REG;
	uint32_t kdef = NO_REG;

	if (!dyn_idx_key(st, in, k, &kreg, &kdef)) return;
	DynKey key = { .root = root_enc, .key_reg = kreg, .key_def = kdef };
	int at = dyn_slot_find(st, &key);

	if (at >= 0) {
		int32_t prev = st->dyn_slots[at].ident;

		if (st->dyn_slots[at].key_def == DYN_KEY_GLOBAL
				&& dyn_scan_invalid(st, st->dyn_slots[at].birth, k, ~kreg)) {
			dyn_slot_update(st, &key, id, k);
			return;
		}
		if (prev >= 0 && prev != id && dyn_killable(st, prev)
				&& !dyn_prev_held(st, prev, k))
			dyn_emit_kill(st, prev, in->src1, type_repr(st->fn->reg_types[in->src2]), k);
	}
	dyn_slot_update(st, &key, id, k);
}

static void dyn_invalidate_container (FnState *st, int32_t root)
{
	if (root < 0) return;
	for (uint32_t i = 0; i < st->dyn_slot_n; i++) {
		if ((int32_t)st->dyn_slots[i].root == root
				|| (int32_t)st->dyn_slots[i].key_reg == root)
			dyn_slot_remove(st, i--);
	}
}

static int dyn_slot_traced (FnState *st, DynSlot *s)
{
	for (uint32_t a = 0; a < st->arg_n; a++) {
		int32_t seen[9];
		uint32_t nseen = 0;
		uint32_t cur = st->args[a].val;

		for (uint32_t hop = 0; hop < 8 && cur < st->nn && nseen < 9; hop++) {
			Repr *r = st->regs + cur;
			int32_t nx = r->load_root >= 0 ? r->load_root
				: (r->alias >= 0 && (uint32_t)r->alias != cur ? r->alias
				: (r->origin >= 0 && (uint32_t)r->origin != cur ? r->origin : -1));

			seen[nseen++] = (int32_t)cur;
			if (nx < 0 || (uint32_t)nx == cur) break;
			cur = (uint32_t)nx;
		}
		for (uint32_t q = 0; q < nseen; q++)
			if (seen[q] == (int32_t)s->root || (uint32_t)seen[q] == s->key_reg) return 1;
	}
	return 0;
}

void dyn_invalidate_call (FnState *st)
{
	for (uint32_t i = 0; i < st->dyn_slot_n; i++)
		if (dyn_slot_traced(st, st->dyn_slots + i)) dyn_slot_remove(st, i--);
}

static void dyn_invalidate_global (FnState *st, uint32_t target)
{
	for (uint32_t i = 0; i < st->dyn_slot_n; i++) {
		DynSlot *s = st->dyn_slots + i;

		if (s->key_def == DYN_KEY_GLOBAL && s->key_reg == ~(uint32_t)target)
			dyn_slot_remove(st, i--);
	}
}

void record_global_elem (FnState *st, int32_t gid, CellRef *c)
{
	uint32_t gi = st->d->idents[gid].root;
	TypeKind gk = type_kind(type_repr(st->ir->globals[gi].type));
	Destroyer *d = st->d;
	int lifo = gk == TK_STRUCT || gk == TK_CLASS;
	uint32_t pos = d->global_elem_count;
	uint32_t first = d->global_elem_count;

	if (c->space == 0 && gk == TK_SLICE) return;
	if (c->space == 0 && gk != TK_STRUCT && gk != TK_ARRAY && gk != TK_CLASS) return;
	for (uint32_t i = 0; i < d->global_elem_count; i++) {
		if (d->global_elems[i].global != gi) continue;
		if (first == d->global_elem_count) first = i;
		if (d->global_elems[i].off == c->off) {
			d->global_elems[i].ident = c->id;
			if (!lifo || i == first) return;
			GlobalElem moved = d->global_elems[i];
			memmove(d->global_elems + first + 1, d->global_elems + first, sizeof(GlobalElem) * (i - first));
			d->global_elems[first] = moved;
			return;
		}
		if (!lifo && pos == d->global_elem_count && d->global_elems[i].off < c->off)
			pos = i;
	}
	if (lifo && first != d->global_elem_count) pos = first;
	if (d->global_elem_count >= d->global_elem_cap) return;
	if (pos < d->global_elem_count)
		memmove(d->global_elems + pos + 1, d->global_elems + pos, sizeof(GlobalElem) * (d->global_elem_count - pos));
	d->global_elems[pos].global = gi;
	d->global_elems[pos].off = c->off;
	d->global_elems[pos].ident = c->id;
	d->global_elem_count++;
}

static int global_elem_held (FnState *st, int32_t prev, int32_t gid, CellRef *c, IRInstr *in)
{
	uint32_t k = c->k;
	int32_t groot = dyn_slot_root(st, in, (int32_t)c->root);
	uint32_t root = groot >= 0 ? slice_canon_root(st, (uint32_t)groot) : c->root;

	for (uint32_t r = 0; r < st->nn; r++) {
		if (st->regs[r].dead) continue;
		if (st->regs[r].prov != prev && st->regs[r].derived != prev) continue;
		if (reg_used_after(st, r, k)) return 1;
		if (st->block_of && k < st->count && reg_live_out(st, st->block_of[k], r)) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *cell = st->cells + i;

		if (cell->dead || (int32_t)cell->ident != prev) continue;
		if (cell->off != c->off) return 1;
		if (cell->root == root || cell->root == c->root
				|| (groot >= 0 && (int32_t)cell->root == groot)
				|| (cell->root < st->nn && st->regs[cell->root].gref == gid))
			continue;
		return 1;
	}
	for (uint32_t g = 0; g < st->d->global_count; g++) {
		if (st->d->global_ids[g] == gid || !st->d->global_value) continue;
		if (st->d->global_value[g] == prev) return 1;
	}
	return 0;
}

TypeId agg_type_at (TypeId t, int64_t off)
{
	TypeId rt = type_repr(t);

	if (type_kind(rt) == TK_STRUCT) {
		for (uint16_t f = 0; f < types[rt].field_count; f++) {
			TypeId ft = types[rt].fields[f].type;
			int64_t fo = (int64_t)types[rt].fields[f].offset;

			if (off >= fo && off < fo + (int64_t)types[ft].size)
				return agg_type_at(ft, off - fo);
		}
		return TYPE_ERROR;
	}
	if (type_kind(rt) == TK_ARRAY) {
		TypeId base = types[rt].base;
		int64_t esz = (int64_t)types[base].size;

		if (!esz) return TYPE_ERROR;
		return agg_type_at(base, off % esz);
	}
	return rt;
}

static TypeId global_slot_type (FnState *st, int32_t gid, int64_t off)
{
	uint32_t gi = st->d->idents[gid].root;

	if (gi >= st->ir->global_count) return TYPE_ERROR;
	return agg_type_at(st->ir->globals[gi].type, off);
}

static int slot_killable (FnState *st, int32_t prev, TypeId slot)
{
	if (prev < 0) return 0;
	Ident *p = st->d->idents + prev;

	if (p->borrowed || p->released || p->dropped || p->exit_scheduled)
		return 0;
	if (type_kind(type_repr(slot)) == TK_CLASS)
		return p->inited && p->destroy_sym != NO_SYMBOL;
	return dyn_killable(st, prev);
}

static int global_is_aggregate (FnState *st, int32_t gid)
{
	uint32_t gi = st->d->idents[gid].root;

	if (gi >= st->ir->global_count) return 0;
	TypeKind k = type_kind(type_repr(st->ir->globals[gi].type));
	return k == TK_STRUCT || k == TK_ARRAY || k == TK_SLICE || k == TK_CLASS;
}

static void global_elem_remove (Destroyer *d, uint32_t gi, int64_t off)
{
	for (uint32_t i = 0; i < d->global_elem_count; i++) {
		if (d->global_elems[i].global != gi || d->global_elems[i].off != off)
			continue;
		memmove(d->global_elems + i, d->global_elems + i + 1,
				sizeof(GlobalElem) * (d->global_elem_count - i - 1));
		d->global_elem_count--;
		return;
	}
}

static int32_t global_elem_find (Destroyer *d, uint32_t gi, int64_t off)
{
	for (uint32_t i = 0; i < d->global_elem_count; i++)
		if (d->global_elems[i].global == gi && d->global_elems[i].off == off)
			return d->global_elems[i].ident;
	return -1;
}

static uint32_t slot_destroy_sym (FnState *st, TypeId slot, Ident *prev, Ident *np)
{
	TypeId rt = type_repr(slot);
	TypeId cls = TYPE_ERROR;

	if (type_kind(rt) == TK_PTR) cls = type_repr(types[rt].base);
	else if (type_kind(rt) == TK_CLASS) cls = rt;
	if (prev && prev->destroy_sym != NO_SYMBOL) return prev->destroy_sym;
	if (np && np->destroy_sym != NO_SYMBOL) return np->destroy_sym;
	if (cls != TYPE_ERROR && type_kind(cls) == TK_CLASS)
		return class_destroy_sym(st->d, cls);
	return NO_SYMBOL;
}

static const char *slot_release_sym (FnState *st, Ident *prev, Ident *np)
{
	if (prev && prev->release_sym) return prev->release_sym;
	if (np && np->release_sym) return np->release_sym;
	if (st->d->ir->dealloc_fn != NO_REG)
		return st->d->ir->fns[st->d->ir->dealloc_fn].sym;
	return "free";
}

static int slot_kill_dup (Destroyer *d, uint32_t fn, uint32_t point, uint32_t reg, uint8_t kind)
{
	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;

		if (in->fn == fn && in->point == point && in->dyn_kill == kind
				&& in->dyn_reg == reg)
			return 1;
	}
	return 0;
}

static void emit_slot_kill (FnState *st, IRInstr *in, TypeId slot, int32_t gid, Ident *prev, Ident *np, uint32_t k)
{
	Destroyer *d = st->d;
	TypeKind kind = type_kind(type_repr(slot));

	if (slot_kill_dup(d, st->fidx, k, in->src1, kind == TK_CLASS ? 3 : 2)) return;
	if (d->insert_count >= d->insert_cap) return;
	Insertion row = {0};
	int32_t ident = prev ? (int32_t)(prev - d->idents) : gid;

	row.fn = st->fidx;
	row.point = k;
	row.ident = (uint32_t)ident;
	row.reg = in->src1;
	row.birth = d->idents[ident].birth;
	row.before = 1;
	row.defer = NO_DEFER;
	row.snap_destroy = slot_destroy_sym(st, slot, prev, np);
	row.snap_release = kind == TK_CLASS ? NULL : slot_release_sym(st, prev, np);
	row.dyn_kill = kind == TK_CLASS ? 3 : 2;
	row.dyn_reg = in->src1;
	row.dyn_type = type_repr(slot);
	d->inserts[d->insert_count++] = row;
	if (prev) kill_clear_escape(d, ident);
}

static int global_slot_force_cycle (FnState *st, uint32_t k)
{
	if (!st->block_of || k >= st->count) return 0;
	return block_in_cycle(st, st->block_of[k])
			|| !fn_runs_once(st->ir, st->fidx);
}

static void global_elem_nonowned_write (FnState *st, IRInstr *in, CellRef *c, int32_t gid, int32_t new_id)
{
	Destroyer *d = st->d;
	uint32_t gi = d->idents[gid].root;
	int32_t prev = global_elem_find(d, gi, c->off);
	TypeId slot = global_slot_type(st, gid, c->off);

	if (prev >= 0 && prev != new_id && slot != TYPE_ERROR) {
		Ident *pp = d->idents + prev;

		if (slot_killable(st, prev, slot)
				&& !global_elem_held(st, prev, gid, c, in)) {
			emit_slot_kill(st, in, slot, gid, pp, NULL, c->k);
			pp->exit_scheduled = 1;
			destroy_mark_dead(st, prev);
		}
	}
	global_elem_remove(d, gi, c->off);
}

static void global_elem_kill (FnState *st, IRInstr *in, CellRef *c, int32_t gid)
{
	Destroyer *d = st->d;
	uint32_t gi = d->idents[gid].root;
	int32_t prev = global_elem_find(d, gi, c->off);
	TypeId slot = global_slot_type(st, gid, c->off);

	if (slot == TYPE_ERROR) return;
	if (prev >= 0 && prev != c->id) {
		Ident *pp = d->idents + prev;

		if (slot_killable(st, prev, slot)
				&& !global_elem_held(st, prev, gid, c, in)) {
			emit_slot_kill(st, in, slot, gid, pp, NULL, c->k);
			pp->exit_scheduled = 1;
			destroy_mark_dead(st, prev);
		}
		return;
	}
	if (global_slot_force_cycle(st, c->k)) {
		Ident *np = c->id >= 0 ? d->idents + c->id : NULL;

		emit_slot_kill(st, in, slot, gid, NULL, np, c->k);
	}
}

static int store_global_direct (FnState *st, IRInstr *in)
{
	int direct = in->src2 < st->nn;

	if (!direct || st->regs[in->src2].load_root < 0) return direct;
	int32_t lr = st->regs[in->src2].load_root;

	if ((uint32_t)lr >= st->nn || st->root_init[lr] < 0) return 1;
	Ident *sp = st->d->idents + st->root_init[lr];

	return sp->escaped || sp->released || sp->dropped;
}

static int store_global_transfer (FnState *st, IRInstr *in, CellRef *c, int32_t gid)
{
	if (gid < 0) return 0;
	int direct = store_global_direct(st, in);
	int dyn = in->src1 < st->nn && st->regs[in->src1].dyn_off;
	Ident *gp = st->d->idents + gid;
	Ident *p = st->d->idents + c->id;

	if (direct && !dyn && !c->was_escaped && !p->released && !p->dropped && !p->borrowed
			&& ((p->kind == IDENT_HEAP && p->owned) || (p->kind == IDENT_STACK && p->inited))) {
		p->escaped = 0;
		p->returned = 1;
		p->in_container = 1;
		gp->owned |= p->owned;
		gp->inited |= p->inited;
		gp->concrete = p->concrete;
		if (p->destroy_sym != NO_SYMBOL) gp->destroy_sym = p->destroy_sym;
		if (p->release_sym) gp->release_sym = p->release_sym;
		global_elem_kill(st, in, c, gid);
		record_global_elem(st, gid, c);
	} else {
		if (st->record && global_is_aggregate(st, gid)) global_elem_nonowned_write(st, in, c, gid, c->id);
		if (st->record && dyn) {
			uint32_t root_enc = 0x80000000u | (uint32_t)gid;

			dyn_slot_kill_prev(st, in, root_enc, c->id, c->k);
		}
		if (!global_is_aggregate(st, gid)) gp->escaped = 1;
		p->escaped = 1;
	}
	touch_ident(st, c->id, c->k);
	touch_ident(st, gid, c->k);
	return 1;
}

static void store_transfer_mark (FnState *st, IRInstr *in, CellRef *c)
{
	int32_t root = (int32_t)c->root;
	int64_t off = c->off;
	uint8_t space = c->space;
	int32_t id = c->id;

	if (root >= 0 && in->op != IR_STR_LOCAL) mark_param_derived(st, in, c);
	int32_t gid = store_global_id(st, in->src1, c->k);
	if (gid >= 0 && (id >= 0 || global_is_aggregate(st, gid))) {
		if (id < 0) global_elem_nonowned_write(st, in, c, gid, -1);
		else store_global_transfer(st, in, c, gid);
		return;
	}
	if (id < 0 || in->op == IR_STR_LOCAL) return;
	if (root < 0) return;
	if (store_hits_global(st, (uint32_t)root, c->reg)) {
		st->d->idents[id].escaped = 1;
		touch_ident(st, id, c->k);
		return;
	}
	int32_t slot = param_slot_of(st, (uint32_t)root);
	if (slot < 0) return;
	st->d->idents[id].returned = 1;
	int32_t at = find_cell(st, (uint32_t)root, off, space);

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
	int64_t soff = -1;

	if (space != 0 || off != 0 || root < 0) return 0;
	if (in->op == IR_STR_LOCAL) return 1;
	if (type_kind(st->fn->reg_types[root]) == TK_SLICE) return 1;
	if (type_kind(st->fn->reg_types[root]) != TK_CLASS) return 0;
	if (!(in->src2 < st->nn)) return 0;
	int32_t srcroot = st->regs[in->src2].load_root;

	if (srcroot < 0) {
		srcroot = load_source_root(st, in->src2, k, &soff);
		if (soff != 0) return 0;
	}
	if (srcroot < 0 || (uint32_t)srcroot >= st->nn) return 0;
	return type_canon(st->fn->reg_types[srcroot])
			== type_canon(st->fn->reg_types[root]);
}

static void store_class_copy_done (FnState *st, IRInstr *in, int32_t root, int64_t off, uint8_t space, uint32_t k)
{
	int32_t cid = -1;
	uint8_t cspace = space;
	int32_t at = root >= 0 ? find_cell(st, (uint32_t)root, off, space) : -1;

	if (at < 0 && root >= 0) {
		at = find_cell(st, (uint32_t)root, off, 0);
		cspace = 0;
	}
	if (at >= 0) cid = (int32_t)st->cells[at].ident;
	CellRef cref = { .root = (uint32_t)root, .id = cid, .off = off,
			.space = cspace, .k = k };

	store_transfer_mark(st, in, &cref);
}

static void handle_store_value (FnState *st, IRInstr *in, CellRef *cref, int32_t root, int64_t off);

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
		store_class_copy_done(st, in, root, off, space, k);
		return;
	}
	if (store_whole_root(st, in, &cref))
		store_reassign_root(st, root, k);
	if (in->src2 < st->nn && st->regs[in->src2].alias >= 0)
		escape_root(st, (uint32_t)st->regs[in->src2].alias);
	store_sret(st, in, root, off);
	handle_store_value(st, in, &cref, root, off);
	if (root >= 0 && (uint32_t)root < st->nn && off == 0 && space == 0
			&& in->src2 < st->nn) {
		TypeId rt = type_repr(st->fn->reg_types[root]);

		if (type_kind(rt) == TK_FN
				|| (type_kind(rt) == TK_PTR && type_kind(types[rt].base) == TK_FN))
			st->regs[root].fn_of = st->regs[in->src2].fn_of;
	}
}

static void dyn_slot_store (FnState *st, IRInstr *in, CellRef *cref, int32_t id, uint32_t k)
{
	if (!st->record) return;
	if (!(in->src2 < st->nn)
			|| type_kind(type_repr(st->fn->reg_types[in->src2])) != TK_PTR)
		return;
	if (store_global_id(st, in->src1, k) >= 0) return;
	int32_t root = dyn_slot_root(st, in, (int32_t)cref->root);

	if (root < 0 || (uint32_t)root >= st->nn) return;
	root = (int32_t)slice_canon_root(st, (uint32_t)root);
	dyn_slot_kill_prev(st, in, (uint32_t)root, id, k);
}

static void dyn_store_invalidate (FnState *st, IRInstr *in, int32_t root, int32_t id, uint32_t k)
{
	uint32_t kreg = NO_REG;
	uint32_t kdef = NO_REG;
	int cand = id >= 0 && in->src2 < st->nn
		&& type_kind(type_repr(st->fn->reg_types[in->src2])) == TK_PTR
		&& dyn_idx_key(st, in, k, &kreg, &kdef)
		&& store_global_id(st, in->src1, k) < 0;

	if (cand) return;
	int32_t croot = dyn_slot_root(st, in, root);

	dyn_invalidate_container(st, croot);
	if (croot != root) dyn_invalidate_container(st, root);
	if (in->op == IR_STR_GLOBAL) dyn_invalidate_global(st, in->target);
}

static int store_global_src_ident (FnState *st, IRInstr *in, int32_t *pid)
{
	if (!(in->src2 < st->nn)) return 0;
	int32_t sr = st->regs[in->src2].load_root;
	int64_t off = st->regs[in->src2].load_off;

	if (sr < 0 || (uint32_t)sr >= st->nn) return 0;
	*pid = st->root_init[sr];
	if (*pid < 0) {
		int32_t at = find_cell(st, (uint32_t)sr, off, 0);

		if (at >= 0) *pid = (int32_t)st->cells[at].ident;
	}
	if (*pid < 0 || (uint32_t)*pid >= st->d->ident_count) return 0;
	Ident *p = st->d->idents + *pid;

	if (p->kind == IDENT_STACK && p->inited && p->destroy_sym != NO_SYMBOL)
		return 1;
	return p->kind == IDENT_PARAM && p->destroy_sym != NO_SYMBOL
			&& type_kind(type_repr(p->cell_type)) == TK_CLASS;
}

static void store_global_take_class (FnState *st, int32_t gid, uint32_t gi, int32_t pid, uint32_t k)
{
	Ident *p = st->d->idents + pid;
	Ident *gp = st->d->idents + gid;

	gp->owned |= p->owned;
	gp->inited |= p->inited;
	if (p->kind == IDENT_PARAM && p->destroy_sym != NO_SYMBOL
			&& type_kind(type_repr(p->cell_type)) == TK_CLASS)
		gp->inited = 1;
	gp->concrete = p->concrete;
	gp->destroy_sym = p->destroy_sym;
	gp->release_sym = p->release_sym;
	gp->escaped = 0;
	gp->released = 0;
	gp->dropped = 0;
	gp->returned = 0;
	p->escaped = 1;
	p->returned = 1;
	p->in_container = 1;
	if (st->d->global_value) st->d->global_value[gi] = pid;
	touch_ident(st, pid, k);
	touch_ident(st, gid, k);
}

static int store_global_class_copy (FnState *st, IRInstr *in, int32_t root, int64_t off, uint32_t k)
{
	if (!st->record) return 0;
	if (root < 0 || (uint32_t)root >= st->nn || off != 0) return 0;
	if (!st->regs[root].addr_global || st->regs[root].gref < 0) return 0;
	if (!st->ir || st->ir->globals == NULL) return 0;
	int32_t gid = st->regs[root].gref;
	if ((uint32_t)gid >= st->d->ident_count) return 0;
	uint32_t gi = st->d->idents[gid].root;
	if (gi >= st->ir->global_count) return 0;
	if (type_kind(type_repr(st->ir->globals[gi].type)) != TK_CLASS) return 0;
	int32_t pid;

	if (!store_global_src_ident(st, in, &pid)) return 0;
	Ident *p = st->d->idents + pid;
	Ident *gp = st->d->idents + gid;
	int32_t prev = st->d->global_value ? st->d->global_value[gi] : -1;

	if (prev == pid) {
		p->escaped = 1;
		p->returned = 1;
		p->in_container = 1;
		return 1;
	}
	if ((gp->owned || gp->inited) && gp->destroy_sym != NO_SYMBOL
			&& !gp->dropped && !gp->released) {
		int held = prev >= 0 ? global_prev_held(st, prev, gid, k) : 0;

		if (!held) global_kill_row(st, gid, gi, k);
	}
	store_global_take_class(st, gid, gi, pid, k);
	return 1;
}

static void handle_store_ident_value (FnState *st, IRInstr *in, CellRef *cref, int32_t id, int32_t root)
{
	uint32_t k = cref->k;

	cref->id = id;
	cref->reg = in->src2;
	cref->was_escaped = st->d->idents[id].escaped;
	handle_store_ident(st, cref);
	if (st->d->idents[id].escaped && !st->d->idents[id].escape_why
			&& store_cast_loss(st, in, root))
		st->d->idents[id].escape_why = ESC_WHY_CAST;
	store_transfer_mark(st, in, cref);
	dyn_slot_store(st, in, cref, id, k);
}

static void handle_store_value (FnState *st, IRInstr *in, CellRef *cref, int32_t root, int64_t off)
{
	uint32_t k = cref->k;
	int32_t id = store_value_id(st, in, k);

	if (store_global_class_copy(st, in, root, off, k)) return;
	dyn_store_invalidate(st, in, root, id, k);
	if (id >= 0 && root < 0 && dyn_mark(st, in->src1, id, k)) {
		dyn_invalidate_container(st, dyn_slot_root(st, in, root));
		return;
	}
	if (id >= 0 && store_through_loaded(st, in, root, off)) {
		dyn_invalidate_container(st, dyn_slot_root(st, in, root));
		st->d->idents[id].escaped = 1;
		touch_ident(st, id, k);
		return;
	}
	if (id >= 0) {
		handle_store_ident_value(st, in, cref, id, root);
		return;
	}
	int32_t inner = -1;

	if (store_inner_class_write(st, in, cref, &inner)) {
		touch_ident(st, inner, k);
		return;
	}
	store_kill_cell(st, in, cref);
	handle_store_copy(st, in, k, root, off, cref->space);
	if (root >= 0) {
		int32_t at = find_cell(st, (uint32_t)root, off, cref->space);
		int32_t cid = at >= 0 ? (int32_t)st->cells[at].ident : -1;

		cref->id = cid;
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
	if (in->dst < st->nn && st->sum.last_ret_class >= 0)
		st->regs[in->dst].class_ret = st->sum.last_ret_class;
	if (in->dst < st->nn && st->sum.last_pre_head >= 0)
		st->regs[in->dst].pre_head = st->sum.last_pre_head;
}

