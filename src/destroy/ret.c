#include "destroy/analysis.h"
static void escape_return_load (FnState *st, uint32_t reg)
{
	if (!st->ret_class || !(reg < st->nn)) return;
	int32_t root = st->regs[reg].load_root;

	if (root >= 0 && st->root_init[root] >= 0)
		st->d->idents[st->root_init[root]].escaped = 1;
}

static void escape_value_cells (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return;
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);

	if (root < 0) return;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 1 && (int32_t)st->cells[i].root == root)
			st->d->idents[st->cells[i].ident].escaped = 1;
}

static void mark_returned (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->prov >= 0) st->d->idents[r->prov].returned = 1;
	if (r->derived >= 0) st->d->idents[r->derived].returned = 1;
	if (r->load_root >= 0 && st->root_init[r->load_root] >= 0)
		st->d->idents[st->root_init[r->load_root]].returned = 1;
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);

	if (root >= 0)
		for (uint32_t i = 0; i < st->ncell; i++)
			if (st->cells[i].space == 1 && (int32_t)st->cells[i].root == root)
				st->d->idents[st->cells[i].ident].returned = 1;
}

static int ret_transfers (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return 0;
	TypeId t = type_repr(st->fn->reg_types[reg]);

	return type_kind(t) == TK_PTR || type_kind(t) == TK_CLASS
			|| type_is_aggregate(t);
}

static int ret_load_is_whole (FnState *st, IRDefer *df, uint32_t reg)
{
	TypeId rt = type_repr(fn_ret_type_at(st->ir, st->fn, 0));
	TypeId vt = type_repr(df->var_type);

	if (!type_ptr_compat(rt, vt) && !(rt == TYPE_u64 && types[vt].size <= 8
			&& (type_kind(vt) == TK_CLASS || type_kind(vt) == TK_STRUCT)))
		return 0;
	Repr *r = st->regs + reg;
	return r->load_root == (int32_t)df->var_reg && r->load_off == 0;
}

static int32_t ret_whole_snap (FnState *st, IRInstr *in)
{
	int32_t did = in->src1 < st->nn ? defer_return_snap(st, in->src1) : -1;

	if (did >= 0) return did;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || df->cell_target || st->snap_ident[s] < 0) continue;
		if (in->src1 < st->nn && ret_load_is_whole(st, df, in->src1))
			return (int32_t)st->snap_ident[s];
		if (in->src2 < st->nn && ret_load_is_whole(st, df, in->src2))
			return (int32_t)st->snap_ident[s];
	}
	return -1;
}

static void ret_mark_may_null (FnState *st, IRInstr *in)
{
	if (st->sum.ret_may_null && st->sum.ret_n > 0 && in->src1 < st->nn
			&& repr_is_null(st->regs + in->src1, st->regs, st->nn))
		st->sum.ret_may_null[0] = 1;
}

static int borrowed_chain (FnState *st, int32_t id)
{
	for (int hop = 0; hop < 64 && id >= 0; hop++) {
		Ident *p = st->d->idents + id;

		if (p->borrowed) return 1;
		if ((int32_t)p->root != (int32_t)st->fn->sret
				&& param_slot_of(st, p->root) >= 0)
			return 1;
		id = p->alias_of;
	}
	return 0;
}

static int reg_borrowed (FnState *st, uint32_t reg, uint32_t k)
{
	int64_t off = 0;
	int32_t root = release_root_of(st, reg, k, &off);
	Repr *r = st->regs + reg;

	if (root >= 0 && root != (int32_t)st->fn->sret
			&& param_slot_of(st, (uint32_t)root) >= 0)
		return 1;
	if (root >= 0 && (uint32_t)root < st->nn
			&& st->regs[root].origin >= 0
			&& (uint32_t)st->regs[root].origin != st->fn->sret
			&& param_slot_of(st, (uint32_t)st->regs[root].origin) >= 0)
		return 1;
	if (r->load_root >= 0) {
		int32_t lr = r->load_root;
		int32_t at = find_cell(st, (uint32_t)lr, r->load_off, 0);

		if (lr >= 0 && (uint32_t)lr < st->nn && st->root_init[lr] >= 0
				&& st->d->idents[st->root_init[lr]].borrowed)
			return 1;
		if (at >= 0 && (st->cells[at].borrowed
				|| st->d->idents[st->cells[at].ident].borrowed))
			return 1;
	}
	return borrowed_chain(st, r->prov);
}

static int sret_slot_borrowed (FnState *st, int64_t off)
{
	for (uint32_t c = 0; c < st->ncell; c++) {
		Cell *cell = st->cells + c;

		if (cell->space != 0 || cell->off != off) continue;
		if ((int32_t)cell->root != (int32_t)st->fn->sret
				&& (int32_t)cell->root != ALIAS_SRET) continue;
		if (cell->borrowed || st->d->idents[cell->ident].borrowed) return 1;
		return borrowed_chain(st, (int32_t)cell->ident);
	}
	return 0;
}

static void sret_track_slots (FnState *st)
{
	uint32_t ret = fn_ret_node(st->ir, st->fn);
	uint32_t n = fn_ret_count(st->ir, st->fn);

	if (st->root_init[st->fn->sret] >= 0)
		ret_track(st, 0, st->root_init[st->fn->sret], 0);
	for (uint32_t i = 0; i < n; i++) {
		int64_t off = ret_off(st->ir, ret, i);

		for (uint32_t c = 0; c < st->ncell; c++) {
			Cell *cell = st->cells + c;

			if (cell->space != 0 || cell->off != off) continue;
			if ((int32_t)cell->root != (int32_t)st->fn->sret
					&& (int32_t)cell->root != ALIAS_SRET) continue;
			ret_track(st, i, (int32_t)cell->ident, 0);
			if (st->sum.ret_borrowed && sret_slot_borrowed(st, off))
				st->sum.ret_borrowed[i] = 1;
		}
	}
}

static int ret_is_global_load (FnState *st, uint32_t reg)
{
	Repr *r = st->regs + reg;
	TypeId t = type_repr(st->fn->reg_types[reg]);

	if (r->gref < 0 || r->prov >= 0 || r->derived >= 0 || r->alias >= 0)
		return 0;
	return type_kind(t) == TK_PTR || type_kind(t) == TK_SLICE;
}

static void ret_escape_source (FnState *st, uint32_t reg)
{
	if (reg >= st->nn) return;
	if (ret_transfers(st, reg) && !ret_is_global_load(st, reg)) {
		escape_repr(st, st->regs + reg, st->root_init);
		escape_value_cells(st, reg);
	}
	escape_return_load(st, reg);
	mark_returned(st, reg);
}

static int32_t sret_cell_root (FnState *st, const Cell *c)
{
	for (uint32_t j = 0; j < st->ncell; j++)
		if (st->cells[j].root == c->root && st->cells[j].space == 0)
			return (int32_t)st->cells[j].ident;
	return -1;
}

static void ret_escape_returned_cells (FnState *st)
{
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;
		int32_t rp = -1;

		if (st->fn->sret != NO_REG && st->fn->sret < st->nn
				&& ((int32_t)c->root == (int32_t)st->fn->sret
					|| (int32_t)c->root == ALIAS_SRET))
			st->d->idents[c->ident].returned = 1;
		if (c->space == 0 || c->root >= st->nn) continue;
		rp = st->regs[c->root].prov;
		if (rp < 0) rp = sret_cell_root(st, c);
		if (rp >= 0 && (int32_t)c->ident != rp && st->d->idents[rp].returned) {
			st->d->idents[c->ident].escaped = 1;
			st->d->idents[c->ident].returned = 1;
		}
	}
}

const char *fn_ret_pre_release (IRFn *fn, uint32_t i)
{
	if (!fn->ret_pre_releases) return NULL;
	uint32_t n = fn->ret_count > 1 ? fn->ret_count : 1;

	return i < n ? fn->ret_pre_releases[i] : NULL;
}

static int defer_definitely_once (FnState *st, IRDefer *df, uint32_t k)
{
	if (df->body_start <= st->start) return 0;
	uint32_t reg_k = df->body_start - 1u - st->start;

	if (reg_k >= st->count || !st->block_of) return 0;
	if (block_in_cycle(st, st->block_of[reg_k])) return 0;
	return defer_reg_dominates(st, df, k, 1);
}

static void mark_return_defers (FnState *st, uint32_t k, int32_t id)
{
	if (id < 0) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || st->snap_ident[s] != id) continue;
		if (!defer_definitely_once(st, df, k)) df->conditional = 1;
	}
}

static void mark_sret_return_defers (FnState *st, uint32_t k)
{
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || !df->returns_value) continue;
		if (!defer_definitely_once(st, df, k)) df->conditional = 1;
	}
}

static void add_early_ret_rows (FnState *st, uint32_t k, int32_t id)
{
	if (!st->record || id < 0) return;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || !df->early_exec || st->snap_ident[s] != id) continue;
		if (df->direct_release && df->body_releases) continue;
		add_defer_exec_row(st, id, df->var_reg, k, st->defer_list[s]);
	}
}

static int arm_row_exists (FnState *st, uint32_t k, uint32_t idx)
{
	Destroyer *d = st->d;

	for (uint32_t j = 0; j < d->insert_count; j++) {
		Insertion *in = d->inserts + j;

		if (in->fn == st->fidx && in->arm_write && in->point == k && in->arm_idx == idx)
			return 1;
	}
	return 0;
}

static void add_arm_row (FnState *st, uint32_t k, uint32_t idx)
{
	Destroyer *d = st->d;
	Insertion row = {0};

	row.fn = st->fidx;
	row.point = k;
	row.reg = NO_REG;
	row.before = 1;
	row.defer = NO_DEFER;
	row.snap_destroy = NO_SYMBOL;
	row.dyn_reg = NO_REG;
	row.dyn_type = TYPE_VOID;
	row.arm_write = 1;
	row.arm_idx = idx;
	d->inserts[d->insert_count++] = row;
}

static void add_unused_param_rows (FnState *st, uint32_t k)
{
	if (!st->record || !st->sum.param_ids) return;
	for (uint32_t slot = 0; slot < st->param_n; slot++) {
		int32_t id = st->sum.param_ids[slot];

		if (id < 0 || !unused_own_param(st, id)) continue;
		Ident *p = st->d->idents + id;

		if (p->dropped || p->released || p->escaped) continue;
		RowSpec rs = { .id = id, .reg = p->root, .owns = 1, .point = k };

		exit_death(st, &rs);
	}
}

static void add_arm_ret_rows (FnState *st, uint32_t k)
{
	IR *ir = st->ir;

	if (!st->record) return;
	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (df->fn != st->fidx || df->arm_global == NO_REG) continue;
		if (arm_row_exists(st, k, i)) continue;
		if (st->d->insert_count >= st->d->insert_cap) continue;
		add_arm_row(st, k, i);
	}
}

static void handle_ret_summary (FnState *st, IRInstr *in, uint32_t k, int32_t did)
{
	int32_t id = in->src1 < st->nn ? value_ident(st, in->src1) : RET_NONE;
	TypeId rt0 = fn_ret_type_at(st->ir, st->fn, 0);

	if (id < 0 && type_kind(type_repr(rt0)) == TK_CLASS
			&& struct_eightbytes(type_repr(rt0)) && in->src1 < st->nn) {
		int32_t cid = class_value_ident(st, in->src1);

		if (cid >= 0) id = cid;
	}
	if (id < 0) id = RET_NONE;
	if (did >= 0 && id == RET_NONE) id = did;
	if (in->src1 != NO_REG) {
		int32_t pid = cell_at_value(st, in->src1);

		ret_track(st, 0, id, did >= 0 && id == did);
		mark_return_defers(st, k, id);
		if (pid >= 0) ret_track_pointee(st, 0, pid);
		ret_mark_may_null(st, in);
		if (st->sum.ret_borrowed && st->sum.ret_n > 0 && reg_borrowed(st, in->src1, k))
			st->sum.ret_borrowed[0] = 1;
	}
	if (st->fn->sret != NO_REG && st->fn->sret < st->nn) {
		sret_track_slots(st);
		mark_sret_return_defers(st, k);
	}
}

void handle_ret (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	int32_t did = ret_whole_snap(st, in);

	if (st->summary) {
		handle_ret_summary(st, in, k, did);
		return;
	}
	if (did >= 0) {
		st->d->idents[did].escaped = 1;
		st->d->idents[did].returned = 1;
	}
	int32_t rid = in->src1 < st->nn ? value_ident(st, in->src1) : -1;

	if (rid < 0) rid = did;
	add_unused_param_rows(st, k);
	add_early_ret_rows(st, k, rid);
	add_arm_ret_rows(st, k);
	ret_escape_source(st, in->src1);
	ret_escape_source(st, in->src2);
	ret_escape_returned_cells(st);
}

void handle_param (FnState *st, IRInstr *in, uint32_t k)
{
	kill_reg(st, in->dst, k);
	if (in->dst >= st->nn) return;
	st->regs[in->dst].origin = (int32_t)in->dst;
	if (in->dst == st->fn->sret) st->regs[in->dst].alias = ALIAS_SRET;
	if (in->target >= st->param_n || st->sum.param_ids[in->target] < 0) return;
	st->regs[in->dst].prov = st->sum.param_ids[in->target];
}

void handle_arg (FnState *st, IRInstr *in, uint32_t k)
{
	st->in_args = 1;
	touch_reg(st, in->src1, k);
	st->in_args = 0;
	if (st->arg_n >= st->count) return;
	st->args[st->arg_n++] = (Pending){ in->target, in->src1 };
}

uint32_t fn_ret_node (IR *ir, IRFn *fn)
{
	if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) return NO_NODE;
	ASTNode *n = ir->ast->nodes + fn->decl;

	if (n->child == NO_NODE) return NO_NODE;
	return ir->ast->nodes[n->child].next_bro;
}

TypeId fn_ret_type_at (IR *ir, IRFn *fn, uint32_t i)
{
	uint32_t ret = fn_ret_node(ir, fn);

	if (ret == NO_NODE) return TYPE_VOID;
	ASTNode *n = ir->ast->nodes + ret;

	if (i == 0) return n->data_type;
	uint32_t c = n->child;

	for (uint32_t k = 1; c != NO_NODE && k < i; k++) c = ir->ast->nodes[c].next_bro;
	return c == NO_NODE ? TYPE_VOID : ir->ast->nodes[c].data_type;
}

uint32_t fn_ret_count (IR *ir, IRFn *fn)
{
	uint32_t ret = fn_ret_node(ir, fn);

	if (ret == NO_NODE) return 0;
	uint32_t n = 1;

	for (uint32_t c = ir->ast->nodes[ret].child; c != NO_NODE; c = ir->ast->nodes[c].next_bro)
		n++;
	return n;
}

static const char *fn_ret_release (IRFn *fn, uint32_t i)
{
	if (fn->ret_count > 1) return fn->ret_releases ? fn->ret_releases[i] : NULL;
	return fn->ret_release;
}

void ret_heap (FnState *st, RetSpec *r)
{
	uint32_t dst = r->root;
	uint32_t k = r->k;
	uint32_t sym = r->sym;
	const char *release = r->release;
	int init = r->init;
	make_heap_ident(st, dst, k);
	if (!(dst < st->nn) || st->regs[dst].prov < 0) return;
	Ident *p = st->d->idents + st->regs[dst].prov;

	p->owned = 1;
	p->release_sym = release;
	if (r->may_null) p->may_null = 1;
	if (!init) return;
	p->inited = 1;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
	if (r->concrete) p->concrete = 1;
}

void ret_cell (FnState *st, RetSpec *r)
{
	uint32_t root = r->root;
	uint32_t off = (uint32_t)r->off;
	uint32_t k = r->k;
	uint32_t i = r->idx;
	uint32_t sym = r->sym;
	const char *release = r->release;
	int init = r->init;
	TypeId type = r->type;
	int32_t id = slotmap_get(&st->cell_ids, k, i);

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		slotmap_set(st, &st->cell_ids, k, i, id);
	}
	Ident *p = st->d->idents + id;

	p->owned = 1;
	p->release_sym = release;
	p->cell_type = type;
	if (r->may_null) p->may_null = 1;
	if (init) {
		p->inited = 1;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
		if (r->concrete) p->concrete = 1;
	}
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 0 });
}

static int ret_pointee_base (TypeId t, TypeId *out)
{
	t = type_repr(t);
	if (type_kind(t) != TK_PTR) return 0;
	*out = types[t].base;
	return *out != TYPE_VOID;
}

static void ret_pointee_cell (FnState *st, RetSpec *r)
{
	uint32_t root = r->root;
	uint32_t off = (uint32_t)r->off;
	uint32_t k = r->k;
	uint32_t i = r->idx;
	const char *release = r->release;
	TypeId type = r->type;
	int32_t id = slotmap_get(&st->cell_ids, k, i);

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		slotmap_set(st, &st->cell_ids, k, i, id);
	}
	Ident *p = st->d->idents + id;

	p->owned = 0;
	p->pointee_owned = 1;
	p->release_sym = release;
	p->cell_type = type;
	{
		TypeId pointee = TYPE_VOID;

		if (ret_pointee_base(type, &pointee) && type_kind(type_repr(pointee)) == TK_PTR
				&& type_kind(type_repr(types[pointee].base)) == TK_CLASS) {
			uint32_t sym = class_destroy_sym(st->d, type_repr(types[pointee].base));

			if (sym != NO_SYMBOL) {
				p->destroy_sym = sym;
				p->inited = 1;
			}
		}
	}
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 0 });
}

static void ret_cell_pointee_owner (FnState *st, IRFn *fn, uint32_t i, uint32_t dst)
{
	Ident *p = st->d->idents + st->regs[dst].prov;
	TypeId pointee = TYPE_VOID;
	TypeId rt = fn_ret_type_at(st->ir, fn, i);

	p->owned = 0;
	p->pointee_owned = 1;
	p->release_sym = fn->ret_cell_release[i];
	p->cell_type = rt;
	if (!ret_pointee_base(rt, &pointee)) return;
	if (type_kind(type_repr(pointee)) != TK_PTR) return;
	if (type_kind(type_repr(types[pointee].base)) != TK_CLASS) return;
	uint32_t sym = class_destroy_sym(st->d, type_repr(types[pointee].base));
	if (sym != NO_SYMBOL) {
		p->destroy_sym = sym;
		p->inited = 1;
	}
}

static void apply_ret_cell_branch (FnState *st, RetCtx *cx)
{
	IRFn *fn = cx->fn;
	IRInstr *in = cx->in;
	uint32_t ret = cx->ret;
	uint32_t i = cx->i;
	uint32_t sret_reg = cx->sret_reg;
	uint32_t k = cx->k;

	if (fn_ret_count(st->ir, fn) == 1 && !fn_uses_sret(st->ir, ret)) {
		if (in->dst >= st->nn) return;
		make_heap_ident(st, in->dst, k);
		if (st->regs[in->dst].prov >= 0)
			ret_cell_pointee_owner(st, fn, i, in->dst);
		return;
	}
	if (sret_reg < st->nn) {
		Repr *r = st->regs + sret_reg;

		if (r->alias >= 0 && r->alias_off == 0 && i < st->ret_stride) {
			RetSpec rs = { .root = (uint32_t)r->alias,
					.off = ret_off(st->ir, ret, i), .k = k, .idx = i,
					.release = fn->ret_cell_release[i],
					.type = fn_ret_type_at(st->ir, fn, i) };

			ret_pointee_cell(st, &rs);
		}
	}
}

typedef struct RetField {
	TypeId t;
	uint16_t f;
	uint32_t root;
	int64_t base;
} RetField;

static int ret_field_is_class (TypeId ft, TypeId *cls, int *is_ptr)
{
	TypeId base = type_repr(ft);

	*is_ptr = 0;
	if (type_kind(base) == TK_PTR
			&& type_kind(type_repr(types[base].base)) == TK_CLASS) {
		*is_ptr = 1;
		*cls = type_repr(types[base].base);
		return 1;
	}
	if (type_kind(base) == TK_CLASS) {
		*cls = base;
		return 1;
	}
	return 0;
}

static void ret_struct_field (FnState *st, RetCtx *cx, RetField *rf)
{
	TypeId cls = TYPE_VOID;
	TypeId ft = type_repr(types[rf->t].fields[rf->f].type);
	int is_ptr = 0;

	if (!ret_field_is_class(ft, &cls, &is_ptr)) return;
	uint32_t sym = class_destroy_sym(st->d, cls);

	if (sym == NO_SYMBOL) return;
	int32_t id = new_ident(st, IDENT_HEAP, cx->k, rf->root);

	if (id < 0) return;
	Ident *p = st->d->idents + id;

	p->owned = (uint8_t)is_ptr;
	p->inited = 1;
	p->destroy_sym = sym;
	p->release_sym = is_ptr ? cx->release : NULL;
	p->cell_type = types[rf->t].fields[rf->f].type;
	put_cell(st, &(CellRef){ .root = rf->root,
			.off = rf->base + (int64_t)types[rf->t].fields[rf->f].offset,
			.id = id, .k = cx->k, .space = 0 });
}

static void ret_struct_fields (FnState *st, RetCtx *cx, uint32_t root, int64_t base)
{
	TypeId t = type_repr(cx->type);
	int made = 0;

	if (type_kind(t) != TK_STRUCT) return;
	for (uint16_t f = 0; f < types[t].field_count; f++) {
		RetField rf = { .t = t, .f = f, .root = root, .base = base };
		int before = st->ncell;

		ret_struct_field(st, cx, &rf);
		if (st->ncell > (uint32_t)before) made = 1;
	}
	if (made && cx->i < st->ret_stride) {
		int32_t whole = slotmap_get(&st->cell_ids, cx->k, cx->i);

		if (whole >= 0) {
			st->d->idents[whole].owned = 0;
			st->d->idents[whole].release_sym = NULL;
		}
	}
}

static void apply_ret_none (FnState *st, RetCtx *cx)
{
	IRFn *fn = cx->fn;
	IRInstr *in = cx->in;
	uint32_t ret = cx->ret;
	uint32_t i = cx->i;
	uint32_t k = cx->k;

	if (!fn->count && fn_ret_count(st->ir, fn) == 1
			&& !fn_uses_sret(st->ir, ret) && in->dst < st->nn
			&& type_kind(fn_ret_type_at(st->ir, fn, i)) == TK_PTR) {
		int32_t id = new_ident(st, IDENT_HEAP, k, in->dst);

		if (id >= 0) {
			st->d->idents[id].unproven = 1;
			st->regs[in->dst].prov = id;
		}
	}
}

static void install_ret_slice_elems (FnState *st, IRFn *fn, uint32_t slot,
		uint32_t root, uint32_t k)
{
	for (uint32_t e = 0; e < fn->ret_elem_count; e++) {
		if (fn->ret_elem_slot[e] != slot) continue;
		int64_t off = fn->ret_elem_off[e];
		int32_t at = find_cell(st, root, off, 2);
		int32_t id = at >= 0 ? (int32_t)st->cells[at].ident : -1;

		if (id < 0) id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) continue;
		Ident *p = st->d->idents + id;

		p->owned = 1;
		p->inited = 1;
		p->escaped = 0;
		p->released = 0;
		p->dropped = 0;
		p->returned = 0;
		p->unproven = 0;
		p->exit_scheduled = 0;
		p->destroy_sym = fn->ret_elem_destroy[e];
		p->release_sym = fn->ret_elem_release[e];
		p->cell_type = fn->ret_elem_type[e];
		set_alias_of(st, id, -1);
		put_cell(st, &(CellRef){ .root = root, .off = off, .id = id,
				.k = k, .space = 2 });
		touch_ident(st, id, k);
	}
}

static void apply_ret_sret (FnState *st, RetCtx *cx)
{
	uint32_t sret_reg = cx->sret_reg;
	uint8_t eff = cx->fn->ret_count > 1 ? cx->fn->ret_effects[cx->i]
			: cx->fn->ret_effect;

	if (sret_reg >= st->nn) return;
	Repr *r = st->regs + sret_reg;

	if (r->alias < 0 || r->alias_off != 0) return;
	uint32_t root = (uint32_t)r->alias;
	if (eff == IR_RET_DROP) {
		int64_t off = ret_off(st->ir, cx->ret, cx->i);

		if (off != 0 || fn_ret_count(st->ir, cx->fn) > 1)
			make_field_ident(st, &(CellRef){ .root = root, .off = off,
					.k = cx->k, .space = 0 }, cx->sym);
		else if (type_kind(st->fn->reg_types[root]) == TK_CLASS)
			root_stack_ident(st, root, cx->sym, cx->k);
		return;
	}
	if (cx->i < st->ret_stride) {
		RetSpec rs = { .root = root, .off = ret_off(st->ir, cx->ret, cx->i),
				.k = cx->k, .idx = cx->i, .sym = cx->sym,
				.release = cx->release, .init = cx->init, .type = cx->type,
				.concrete = cx->concrete,
				.may_null = cx->fn->ret_may_null ? cx->fn->ret_may_null[cx->i] : 0 };

		ret_cell(st, &rs);
		ret_struct_fields(st, cx, root, rs.off);
		install_ret_slice_elems(st, cx->fn, cx->i, root, cx->k);
	}
}

static void ret_packed_destroy (FnState *st, TypeId t, uint32_t dst)
{
	TypeId cls = TYPE_VOID;
	int is_ptr = 0;

	if (dst >= st->nn || st->regs[dst].prov < 0) return;
	t = type_repr(t);
	if (type_kind(t) != TK_STRUCT || types[t].field_count < 1) return;
	if (types[t].fields[0].offset != 0) return;
	if (!ret_field_is_class(type_repr(types[t].fields[0].type), &cls, &is_ptr)
			|| !is_ptr)
		return;
	uint32_t dsym = class_destroy_sym(st->d, cls);

	if (dsym != NO_SYMBOL) {
		st->d->idents[st->regs[dst].prov].destroy_sym = dsym;
		st->d->idents[st->regs[dst].prov].inited = 1;
	}
}

static void apply_ret_value (FnState *st, RetCtx *cx)
{
	IRFn *fn = cx->fn;
	IRInstr *in = cx->in;
	uint32_t ret = cx->ret;
	uint32_t i = cx->i;
	uint32_t k = cx->k;
	uint8_t eff = fn->ret_count > 1 ? fn->ret_effects[i] : fn->ret_effect;
	TypeId t = fn_ret_type_at(st->ir, fn, i);
	uint32_t sym = class_sym_of(st->d, t);
	uint8_t concrete = 0;

	if (fn->ret_destroy_syms && fn->ret_destroy_syms[i] != NO_SYMBOL
			&& fn->ret_destroy_syms[i]) {
		sym = fn->ret_destroy_syms[i];
		concrete = 1;
	}

	const char *release = (eff == IR_RET_RELEASE || eff == IR_RET_DELETE)
			? fn_ret_release(fn, i) : NULL;
	int init = eff == IR_RET_DELETE || eff == IR_RET_DROP;

	if (fn_ret_count(st->ir, fn) == 1 && !fn_uses_sret(st->ir, ret)) {
		if (in->dst >= st->nn) return;
		if (eff == IR_RET_DROP) {
			st->regs[in->dst].class_ret = (int32_t)sym;
			st->sum.last_ret_class = (int32_t)sym;
		} else {
			RetSpec rs = { .root = in->dst, .k = k, .sym = sym,
					.release = release, .init = init, .concrete = concrete,
					.may_null = fn->ret_may_null ? fn->ret_may_null[i] : 0 };

			ret_heap(st, &rs);
			ret_packed_destroy(st, t, in->dst);
		}
		return;
	}
	cx->sym = sym;
	cx->release = release;
	cx->init = init;
	cx->concrete = concrete;
	cx->type = t;
	apply_ret_sret(st, cx);
}

void apply_one_ret (FnState *st, RetCtx *cx)
{
	IRFn *fn = cx->fn;
	uint32_t i = cx->i;
	uint8_t eff = fn->ret_count > 1 ? fn->ret_effects[i] : fn->ret_effect;
	uint32_t nslot = fn->ret_count > 1 ? fn->ret_count : 1;

	if (fn->ret_cell && i < nslot && fn->ret_cell[i]) {
		apply_ret_cell_branch(st, cx);
		return;
	}
	if (eff == IR_RET_NONE) {
		apply_ret_none(st, cx);
		return;
	}
	apply_ret_value(st, cx);
}
