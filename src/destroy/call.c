#include "destroy/analysis.h"
static void reg_add (FnState *st, uint32_t reg, uint32_t target, int *changed)
{
	uint32_t *set = st->reg_set + reg * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->reg_n[reg]; i++)
		if (set[i] == target) return;
	if (st->reg_n[reg] >= INDIRECT_CAP) {
		if (!st->reg_opaque[reg]) {
			st->reg_opaque[reg] = 1;
			*changed = 1;
		}
		return;
	}
	set[st->reg_n[reg]++] = target;
	*changed = 1;
}

static void slot_add (FnState *st, uint32_t slot, uint32_t target, int *changed)
{
	uint32_t *set = st->slot_set + slot * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->slot_n[slot]; i++)
		if (set[i] == target) return;
	if (st->slot_n[slot] >= INDIRECT_CAP) {
		if (!st->slot_opaque[slot]) {
			st->slot_opaque[slot] = 1;
			*changed = 1;
		}
		return;
	}
	set[st->slot_n[slot]++] = target;
	*changed = 1;
}

static void reg_add_all (FnState *st, uint32_t reg, uint32_t *set, uint32_t n, int *changed)
{
	for (uint32_t i = 0; i < n; i++)
		reg_add(st, reg, set[i], changed);
}

static void slot_add_reg (FnState *st, uint32_t slot, uint32_t reg, int *changed)
{
	uint32_t *set = st->reg_set + reg * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->reg_n[reg]; i++)
		slot_add(st, slot, set[i], changed);
	if ((st->reg_opaque[reg] || !st->reg_n[reg]) && !st->slot_opaque[slot]) {
		st->slot_opaque[slot] = 1;
		*changed = 1;
	}
}

static void reg_mark_opaque (FnState *st, uint32_t reg, int *changed)
{
	if (reg < st->nn && !st->reg_opaque[reg]) {
		st->reg_opaque[reg] = 1;
		*changed = 1;
	}
}

static void fnptrs_copy (FnState *st, IRInstr *in, int *changed, int from_slot)
{
	if (!(in->dst < st->nn) || !(in->src1 < st->nn)) return;
	uint32_t *set = (from_slot ? st->slot_set : st->reg_set)
			+ in->src1 * INDIRECT_CAP;
	uint32_t *cnt = from_slot ? st->slot_n : st->reg_n;
	uint8_t *opaque = from_slot ? st->slot_opaque : st->reg_opaque;

	reg_add_all(st, in->dst, set, cnt[in->src1], changed);
	if (opaque[in->src1] || st->slot_opaque[in->src1] || st->slot_stale[in->src1])
		reg_mark_opaque(st, in->dst, changed);
}

static void fnptrs_step (FnState *st, IRInstr *in, int *changed)
{
	switch (in->op)
	{
	case IR_FN_ADDR:
		if (in->dst < st->nn) reg_add(st, in->dst, in->target, changed);
		return;
	case IR_MOVE: case IR_EXTEND: case IR_CVT:
		fnptrs_copy(st, in, changed, 0);
		return;
	case IR_LD_LOCAL:
		fnptrs_copy(st, in, changed, 1);
		return;
	case IR_PARAM:
		reg_mark_opaque(st, in->dst, changed);
		return;
	case IR_ADDR_LOCAL:
		if (in->src1 < st->nn && !st->slot_opaque[in->src1]) {
			st->slot_opaque[in->src1] = 1;
			*changed = 1;
		}
		return;
	case IR_STR_LOCAL:
		if (in->src1 < st->nn && in->src2 < st->nn)
			slot_add_reg(st, in->src1, in->src2, changed);
		return;
	default:
		if (in->dst < st->nn && in->dst != NO_REG)
			reg_mark_opaque(st, in->dst, changed);
		return;
	}
}

static void scan_fixpoint (FnState *st)
{
	for (uint32_t pass = 0; pass < 64; pass++) {
		int changed = 0;

		for (uint32_t k = 0; k < st->count; k++)
			fnptrs_step(st, st->ir->instrs + st->start + k, &changed);
		if (!changed) {
			st->call_ready = 1;
			return;
		}
	}
}

static int callee_supported (FnState *st, IRFn *cf)
{
	ASTNode *n;

	if (cf->ret_count > 1) return 0;
	if (type_is_aggregate(cf->ret_type)) return 0;
	if (cf->decl == NO_NODE || cf->decl >= st->ir->ast->count) return 1;
	n = st->ir->ast->nodes + cf->decl;
	if (n->flags & (NODE_FLAG_DESTROY | NODE_FLAG_INIT | NODE_FLAG_METHOD)) return 0;
	return 1;
}

static void scan_snapshot (FnState *st)
{
	st->call_off = alloc_bytes(st->ir, sizeof(uint32_t) * st->count);
	st->call_n = alloc_bytes(st->ir, sizeof(uint32_t) * st->count);
	st->call_pool = alloc_bytes(st->ir, sizeof(uint32_t) * st->count * INDIRECT_CAP);
	uint32_t used = 0;

	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;
		uint32_t *set;
		int ok = 1;

		st->call_off[k] = used;
		if (in->op != IR_CALL_IND || !(in->src1 < st->nn)) continue;
		if (st->reg_opaque[in->src1] || !st->reg_n[in->src1]) continue;
		set = st->reg_set + in->src1 * INDIRECT_CAP;
		for (uint32_t i = 0; i < st->reg_n[in->src1]; i++)
			if (!callee_supported(st, st->ir->fns + set[i])) ok = 0;
		if (!ok) continue;
		for (uint32_t i = 0; i < st->reg_n[in->src1]; i++)
			st->call_pool[used++] = set[i];
		st->call_n[k] = st->reg_n[in->src1];
	}
}

static int fnptr_any_set (FnState *st)
{
	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;
		uint32_t *set;
		int ok = 1;

		if (in->op != IR_CALL_IND || !(in->src1 < st->nn)) continue;
		if (st->reg_opaque[in->src1] || !st->reg_n[in->src1]) continue;
		set = st->reg_set + in->src1 * INDIRECT_CAP;
		for (uint32_t i = 0; i < st->reg_n[in->src1]; i++)
			if (!callee_supported(st, st->ir->fns + set[i])) ok = 0;
		if (ok) return 1;
	}
	return 0;
}

void scan_fnptrs (FnState *st)
{
	uint32_t n_ind = 0;

	for (uint32_t k = 0; k < st->count; k++)
		if (st->ir->instrs[st->start + k].op == IR_CALL_IND) n_ind++;
	if (!n_ind) return;
	st->reg_opaque = alloc_bytes(st->ir, st->nn);
	st->reg_n = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn);
	st->reg_set = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn * INDIRECT_CAP);
	st->slot_opaque = alloc_bytes(st->ir, st->nn);
	st->slot_stale = alloc_bytes(st->ir, st->nn);
	st->slot_n = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn);
	st->slot_set = alloc_bytes(st->ir, sizeof(uint32_t) * st->nn * INDIRECT_CAP);
	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->op != IR_STR_PTR || !(in->src2 < st->nn)) continue;
		TypeId t = type_repr(st->fn->reg_types[in->src2]);

		if (type_kind(t) == TK_FN
				|| (type_kind(t) == TK_PTR && type_kind(types[t].base) == TK_FN)) {
			memset(st->slot_stale, 1, st->nn);
			break;
		}
	}
	scan_fixpoint(st);
	if (st->call_ready && fnptr_any_set(st)) scan_snapshot(st);
}

static int ind_join_set (FnState *st, uint32_t k, uint32_t **set, uint32_t *n)
{
	if (!st->call_pool || k >= st->count || !st->call_n[k]) return 0;
	*set = st->call_pool + st->call_off[k];
	*n = st->call_n[k];
	return 1;
}

static uint8_t join_eff (FnState *st, uint32_t *set, uint32_t n, uint32_t slot)
{
	uint8_t joined = 0;

	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];
		uint8_t eff;

		if (cf->param_cell && slot < cf->param_count && cf->param_cell[slot])
			eff = IR_EFFECT_ESCAPE;
		else if (cf->has_effects && cf->param_effects && slot < cf->effect_count)
			eff = cf->param_effects[slot];
		else if (cf->has_vararg_effect && slot >= cf->param_count)
			eff = cf->vararg_effect;
		else
			eff = IR_EFFECT_ESCAPE;
		if (!i) joined = eff;
		else if (eff != joined) return IR_EFFECT_ESCAPE;
	}
	return joined;
}

int release_same (const char *a, const char *b)
{
	if (!a) a = "free";
	if (!b) b = "free";
	return strcmp(a, b) == 0;
}

static int join_any_may_null (FnState *st, uint32_t *set, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];

		if (cf->ret_may_null && cf->ret_may_null[0]) return 1;
		if (cf->is_extern) return 1;
	}
	return 0;
}

static void join_ret (FnState *st, IRInstr *in, uint32_t *set, uint32_t n, uint32_t k)
{
	IRFn *cf0 = st->ir->fns + set[0];
	uint8_t eff = cf0->ret_effect;
	int uniform = 1;
	int any = 0;

	if (in->dst >= st->nn) return;
	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];

		if (cf->ret_effect != eff) uniform = 0;
		if (cf->ret_effect != IR_RET_NONE) any = 1;
	}
	int may_null = join_any_may_null(st, set, n);
	if (uniform && eff == IR_RET_NONE) return;
	if (uniform && eff == IR_RET_RELEASE) {
		int same = 1;

		for (uint32_t i = 1; i < n; i++)
			if (!release_same(cf0->ret_release, st->ir->fns[set[i]].ret_release))
				same = 0;
		if (same) {
			RetSpec rs = { .root = in->dst, .k = k, .sym = NO_SYMBOL,
					.release = cf0->ret_release, .may_null = (uint8_t)may_null };

			ret_heap(st, &rs);
			return;
		}
	}
	if (!any) return;
	RetSpec rs = { .root = in->dst, .k = k, .sym = NO_SYMBOL,
			.release = cf0->ret_release, .may_null = (uint8_t)may_null };

	ret_heap(st, &rs);
	Repr *r = st->regs + in->dst;

	escape_ident(st->d, r->prov >= 0 ? r->prov : r->derived, ESC_WHY_INDIRECT);
}

static void ind_mark_arg (FnState *st, uint32_t val)
{
	Repr *r;

	if (!(val < st->nn)) return;
	r = st->regs + val;
	escape_ident(st->d, r->prov, ESC_WHY_INDIRECT);
	escape_ident(st->d, r->derived, ESC_WHY_INDIRECT);
}

static void apply_ret (FnState *st, IRFn *fn, IRInstr *in, uint32_t k, uint32_t sret_reg)
{
	uint32_t ret = fn_ret_node(st->ir, fn);
	uint32_t n = fn_ret_count(st->ir, fn);

	st->sum.last_ret_class = -1;
	if (ret == NO_NODE) {
		if (in->dst < st->nn && fn->ret_effect != IR_RET_NONE) {
			uint8_t may_null = fn->ret_may_null ? fn->ret_may_null[0]
					: (uint8_t)fn->is_extern;
			RetSpec rs = { .root = in->dst, .k = k, .sym = NO_SYMBOL,
					.release = fn->ret_release,
					.init = fn->ret_effect == IR_RET_DELETE,
					.may_null = may_null };

			ret_heap(st, &rs);
		}
		return;
	}
	if (!n) return;
	if (n > 1 && !fn->ret_effects) return;
	for (uint32_t i = 0; i < n; i++) {
		RetCtx cx = { .fn = fn, .in = in, .ret = ret, .i = i,
				.sret_reg = sret_reg, .k = k };

		apply_one_ret(st, &cx);
	}
}

typedef struct CallCtx {
	FnState *st;
	IRInstr *in;
	uint32_t k;
	IRFn *fn;
	int joined;
	uint32_t *jset;
	uint32_t jn;
	int32_t alias_val;
	uint32_t sret_reg;
	uint32_t first_arg;
	uint32_t n_args;
	int sret;
} CallCtx;

static void call_apply_args (CallCtx *cx)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;

	for (uint32_t i = 0; i < st->arg_n; i++) {
		Pending p = st->args[i];
		uint8_t eff = IR_EFFECT_ESCAPE;

		touch_reg(st, p.val, cx->k);
		if (p.val < st->nn && st->regs[p.val].alias >= 0
				&& (uint32_t)st->regs[p.val].alias < st->nn)
			st->regs[st->regs[p.val].alias].fn_of = -1;
		if (i == 0) cx->first_arg = p.val;
		if (fn && fn->has_effects && fn->param_effects && p.slot < fn->effect_count)
			eff = fn->param_effects[p.slot];
		else if (fn && fn->has_vararg_effect && p.slot >= fn->param_count)
			eff = fn->vararg_effect;
		else if (cx->joined)
			eff = join_eff(st, cx->jset, cx->jn, p.slot);
		uint8_t cell = fn && fn->param_cell && p.slot < fn->param_count
				? fn->param_cell[p.slot] : 0;

		if (fn && fn->ret_alias_valid && p.slot == fn->ret_alias_arg) {
			cx->alias_val = (int32_t)p.val;
			continue;
		}
		EffectSpec es = { .reg = p.val, .eff = eff,
				.sym = fn ? fn->destroy_sym : NO_SYMBOL, .k = cx->k,
				.callee = fn, .cells = !cell };

		apply_effect(st, &es);
		if (cx->joined && eff == IR_EFFECT_ESCAPE) ind_mark_arg(st, p.val);
		if (cell == 1) param_consume(st, p.val, fn, cx->k);
		else if (cell == 2) param_own(st, fn, p.val, p.slot, cx->k);
		if (cx->sret && p.slot == 0) cx->sret_reg = p.val;
	}
}

static void call_destroy_nop (CallCtx *cx)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;
	IRInstr *in = cx->in;

	if (!(fn && fn->decl != NO_NODE && fn->decl < st->ir->ast->count
			&& (st->ir->ast->nodes[fn->decl].flags & NODE_FLAG_DESTROY)
			&& cx->first_arg != NO_REG && cx->first_arg < st->nn))
		return;
	Repr *r = st->regs + cx->first_arg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (!(id >= 0 && st->d->idents[id].kind == IDENT_HEAP
			&& !st->d->idents[id].inited))
		return;
	in->op = IR_NOP;
	in->dst = NO_REG;
	in->src1 = NO_REG;
	in->src2 = NO_REG;
	for (uint32_t a = 1; a <= cx->n_args; a++)
		if (cx->k >= a && st->ir->instrs[st->start + cx->k - a].op == IR_ARG) {
			IRInstr *ai = st->ir->instrs + st->start + cx->k - a;

			ai->op = IR_NOP;
			ai->src1 = NO_REG;
		}
}

static void call_finish_ret (CallCtx *cx, int ind)
{
	FnState *st = cx->st;
	IRInstr *in = cx->in;
	IRFn *fn = cx->fn;
	uint32_t k = cx->k;

	kill_reg(st, in->dst, k);
	if (in->dst < st->nn) st->regs[in->dst].from_call = 1;
	if (cx->alias_val >= 0 && in->dst < st->nn && (uint32_t)cx->alias_val < st->nn) {
		st->regs[in->dst] = st->regs[cx->alias_val];
		st->regs[in->dst].from_call = 1;
		st->use_k[in->dst] = k;
		return;
	}
	if (cx->joined) {
		join_ret(st, in, cx->jset, cx->jn, k);
		return;
	}
	if (ind || !fn || (!fn->has_effects && fn->count)) return;
	apply_ret(st, fn, in, k, cx->sret_reg);
}

static TypeId fn_param_type (IR *ir, IRFn *fn, uint32_t slot)
{
	for (uint32_t k = 0; k < fn->count; k++) {
		IRInstr *in = ir->instrs + fn->start + k;

		if (in->op == IR_PARAM && in->target == slot)
			return in->data_type;
	}
	return TYPE_ERROR;
}

static void apply_transfer_install (FnState *st, IRFn *fn, uint32_t i, CellRef *c)
{
	TypeId root_t = st->fn->reg_types[c->root];

	if (c->space && type_kind(root_t) == TK_PTR
			&& type_kind(types[root_t].base) != TK_CLASS)
		root_t = fn_param_type(st->ir, fn, fn->field_rec_slot[i]);
	if (destroy_releases_field(st, root_t, c->off)) return;
	if (find_cell(st, c->root, c->off, c->space) >= 0)
		kill_cell(st, c->root, c->off, c->k, c->space);
	if (type_kind(fn->field_rec_type[i]) == TK_CLASS) {
		make_field_ident(st, c, fn->field_rec_destroy[i]);
		return;
	}
	int32_t id = new_ident(st, IDENT_HEAP, c->k, c->root);
	Ident *p;

	if (id < 0) return;
	p = st->d->idents + id;
	p->owned = 1;
	p->inited = fn->field_rec_destroy[i] != NO_SYMBOL;
	p->release_sym = fn->field_rec_release[i];
	p->destroy_sym = fn->field_rec_destroy[i];
	p->cell_type = fn->field_rec_type[i];
	c->id = id;
	put_cell(st, c);
	touch_ident(st, id, c->k);
}

static void apply_one_transfer (FnState *st, IRFn *fn, uint32_t i, uint32_t k)
{
	uint32_t reg = NO_REG;
	int64_t off;
	uint32_t root;
	uint8_t space = 0;

	for (uint32_t a = 0; a < st->arg_n; a++)
		if (st->args[a].slot == fn->field_rec_slot[i]) reg = st->args[a].val;
	if (!(reg < st->nn)) return;
	if (st->regs[reg].alias >= 0) {
		root = (uint32_t)st->regs[reg].alias;
		off = st->regs[reg].alias_off + fn->field_rec_off[i];
	} else {
		if (st->regs[reg].alias == ALIAS_SRET) return;
		off = 0;
		int32_t proot = pointee_root(st, reg, &off);

		if (proot < 0) return;
		root = (uint32_t)proot;
		space = 1;
		off += fn->field_rec_off[i];
	}
	if (root >= st->nn) return;
	CellRef c = { .root = root, .off = off, .k = k, .space = space };

	apply_transfer_install(st, fn, i, &c);
}

static void apply_field_transfers (FnState *st, IRFn *fn, uint32_t k)
{
	if (!fn->field_rec_count) return;
	for (uint32_t i = 0; i < fn->field_rec_count; i++)
		if (fn->field_rec_kind[i] == FREC_TRANSFER)
			apply_one_transfer(st, fn, i, k);
}
static void apply_release_records (FnState *st, IRFn *fn, uint32_t k)
{
	if (!st->summary || !fn->field_rec_count) return;
	for (uint32_t i = 0; i < fn->field_rec_count; i++) {
		uint32_t reg = NO_REG;

		if (fn->field_rec_kind[i] != FREC_RELEASE) continue;
		for (uint32_t a = 0; a < st->arg_n; a++)
			if (st->args[a].slot == fn->field_rec_slot[i]) reg = st->args[a].val;
		if (!(reg < st->nn)) continue;
		int64_t off = fn->field_rec_off[i];
		int32_t root = release_root_of(st, reg, k, &off);

		if (root < 0 || (uint32_t)root >= st->nn) continue;
		int32_t slot = param_slot_of(st, (uint32_t)root);

		if (slot < 0) continue;
		TypeId ft = field_type_at(st, (uint32_t)root, off);

		if (ft == TYPE_ERROR) ft = fn->field_rec_type[i];
		FieldRecSpec rs = { .kind = FREC_RELEASE, .slot = (uint32_t)slot,
				.off = off, .type = ft,
				.release = fn->field_rec_release[i],
				.destroy = fn->field_rec_destroy[i] };

		field_rec_add(st, &rs);
	}
}

void apply_call (FnState *st, IRInstr *in, uint32_t k)
{
	int ind = in->op == IR_CALL_IND;
	IRFn *fn = ind ? NULL : st->ir->fns + in->target;
	CallCtx cx;

	if (ind && in->src1 < st->nn && st->regs[in->src1].fn_of >= 0
			&& (uint32_t)st->regs[in->src1].fn_of < st->ir->fn_count) {
		fn = st->ir->fns + st->regs[in->src1].fn_of;
		ind = 0;
	}
	memset(&cx, 0, sizeof(cx));
	cx.st = st;
	cx.in = in;
	cx.k = k;
	cx.fn = fn;
	cx.alias_val = -1;
	cx.sret_reg = NO_REG;
	cx.first_arg = NO_REG;
	cx.n_args = st->arg_n;
	cx.joined = ind && ind_join_set(st, k, &cx.jset, &cx.jn);
	uint32_t rnode = fn ? fn_ret_node(st->ir, fn) : NO_NODE;

	cx.sret = rnode != NO_NODE && fn_uses_sret(st->ir, rnode);
	if (ind) touch_reg(st, in->src1, k);
	st->in_args = 1;
	call_apply_args(&cx);
	if (fn) apply_field_transfers(st, fn, k);
	if (fn) apply_release_records(st, fn, k);
	if (ind && !cx.joined)
		for (uint32_t i = 0; i < st->arg_n; i++)
			ind_mark_arg(st, st->args[i].val);
	st->in_args = 0;
	st->arg_n = 0;
	call_destroy_nop(&cx);
	call_finish_ret(&cx, ind);
}


