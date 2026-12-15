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
	TypeId t;

	if (!(reg < st->nn)) return 0;
	t = type_repr(st->fn->reg_types[reg]);
	return type_kind(t) == TK_PTR || type_kind(t) == TK_CLASS
			|| type_is_aggregate(t);
}

static int32_t ret_whole_snap (FnState *st, IRInstr *in)
{
	int32_t did = in->src1 < st->nn ? defer_return_snap(st, in->src1) : -1;

	if (did >= 0) return did;
	if (in->src1 >= st->nn || in->src2 >= st->nn) return -1;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];
		Repr *r1 = st->regs + in->src1;
		Repr *r2 = st->regs + in->src2;

		if (!df->smart || df->cell_target || st->snap_ident[s] < 0) continue;
		if ((r1->load_root == (int32_t)df->var_reg && r1->load_off == 0)
				|| (r2->load_root == (int32_t)df->var_reg && r2->load_off == 0))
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

void handle_ret (FnState *st, IRInstr *in, uint32_t k)
{
	touch_reg(st, in->src1, k);
	touch_reg(st, in->src2, k);
	int32_t did = ret_whole_snap(st, in);
	if (st->summary) {
		int32_t id = in->src1 < st->nn && st->regs[in->src1].prov >= 0
				? st->regs[in->src1].prov : RET_NONE;

		if (did >= 0 && id == RET_NONE) id = did;
		if (in->src1 != NO_REG) {
			int32_t pid = cell_at_value(st, in->src1);

			ret_track(st, 0, id, did >= 0 && id == did);
			if (pid >= 0) ret_track_pointee(st, 0, pid);
			ret_mark_may_null(st, in);
		}
		return;
	}
	if (did >= 0) {
		st->d->idents[did].escaped = 1;
		st->d->idents[did].returned = 1;
	}
	if (in->src1 < st->nn && ret_transfers(st, in->src1))
		escape_repr(st, st->regs + in->src1, st->root_init);
	if (in->src2 < st->nn && ret_transfers(st, in->src2))
		escape_repr(st, st->regs + in->src2, st->root_init);
	escape_return_load(st, in->src1);
	escape_return_load(st, in->src2);
	if (ret_transfers(st, in->src1)) escape_value_cells(st, in->src1);
	if (ret_transfers(st, in->src2)) escape_value_cells(st, in->src2);
	mark_returned(st, in->src1);
	mark_returned(st, in->src2);
	if (st->fn->sret != NO_REG && st->fn->sret < st->nn)
		for (uint32_t i = 0; i < st->ncell; i++)
			if ((int32_t)st->cells[i].root == (int32_t)st->fn->sret
					|| (int32_t)st->cells[i].root == ALIAS_SRET)
				st->d->idents[st->cells[i].ident].returned = 1;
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
	int32_t id = st->cell_ids[k * st->ret_stride + i];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		st->cell_ids[k * st->ret_stride + i] = id;
	}
	Ident *p = st->d->idents + id;

	p->owned = 1;
	p->release_sym = release;
	p->cell_type = type;
	if (r->may_null) p->may_null = 1;
	if (init) {
		p->inited = 1;
		if (sym != NO_SYMBOL) p->destroy_sym = sym;
	}
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 0 });
}

static void ret_pointee_cell (FnState *st, RetSpec *r)
{
	uint32_t root = r->root;
	uint32_t off = (uint32_t)r->off;
	uint32_t k = r->k;
	uint32_t i = r->idx;
	const char *release = r->release;
	TypeId type = r->type;
	int32_t id = st->cell_ids[k * st->ret_stride + i];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, root);
		if (id < 0) return;
		st->cell_ids[k * st->ret_stride + i] = id;
	}
	Ident *p = st->d->idents + id;

	p->owned = 0;
	p->pointee_owned = 1;
	p->release_sym = release;
	p->cell_type = type;
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 0 });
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
		if (in->dst < st->nn) {
			make_heap_ident(st, in->dst, k);
			if (st->regs[in->dst].prov >= 0) {
				Ident *p = st->d->idents + st->regs[in->dst].prov;

				p->owned = 0;
				p->pointee_owned = 1;
				p->release_sym = fn->ret_cell_release[i];
			}
		}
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

static void apply_ret_sret (FnState *st, RetCtx *cx)
{
	uint32_t sret_reg = cx->sret_reg;
	uint8_t eff = cx->fn->ret_count > 1 ? cx->fn->ret_effects[cx->i]
			: cx->fn->ret_effect;
	Repr *r;
	uint32_t root;

	if (sret_reg >= st->nn) return;
	r = st->regs + sret_reg;
	if (r->alias < 0 || r->alias_off != 0) return;
	root = (uint32_t)r->alias;
	if (eff == IR_RET_DROP) {
		if (type_kind(st->fn->reg_types[root]) == TK_CLASS)
			root_stack_ident(st, root, cx->sym, cx->k);
		return;
	}
	if (cx->i < st->ret_stride) {
		RetSpec rs = { .root = root, .off = ret_off(st->ir, cx->ret, cx->i),
				.k = cx->k, .idx = cx->i, .sym = cx->sym,
				.release = cx->release, .init = cx->init, .type = cx->type,
				.may_null = cx->fn->ret_may_null ? cx->fn->ret_may_null[cx->i] : 0 };

		ret_cell(st, &rs);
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
					.release = release, .init = init,
					.may_null = fn->ret_may_null ? fn->ret_may_null[i] : 0 };

			ret_heap(st, &rs);
		}
		return;
	}
	cx->sym = sym;
	cx->release = release;
	cx->init = init;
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
