#include "destroy/analysis.h"
static void set_ret_class (FnState *st)
{
	IR *ir = st->ir;

	if (st->fn->decl == NO_NODE || st->fn->decl >= ir->ast->count) return;
	ASTNode *decl = ir->ast->nodes + st->fn->decl;

	if (decl->child == NO_NODE) return;
	uint32_t ret = ir->ast->nodes[decl->child].next_bro;

	if (ret != NO_NODE)
		st->ret_class = type_kind(ir->ast->nodes[ret].data_type) == TK_CLASS;
}

int fn_eligible (Destroyer *d, uint32_t f)
{
	IRFn *fn = d->ir->fns + f;

	if (fn->is_extern || fn->is_destroy || fn->count < 2) return 0;
	if (fn->reg_count == 0) return 0;
	if (d->defer_mode == DESTROY_BLOCK)
		for (uint32_t i = 0; i < d->ir->defer_count; i++)
			if (d->ir->defers[i].fn == f) return 0;
	return 1;
}

static void setup_param_ident (FnState *st, IRInstr *in, uint32_t k, int summary)
{
	uint32_t slot = in->target;
	int own = st->fn->param_releases && slot < st->fn->param_count
			&& st->fn->param_releases[slot];
	int hoist = st->fn->hoist_escape_valid && slot == st->fn->hoist_escape_arg;

	if (!summary && !own && !hoist) return;
	int32_t id = new_ident(st, IDENT_PARAM, k, in->dst);

	if (id < 0) return;
	st->sum.param_ids[slot] = id;
	if (!own && !hoist) return;
	Ident *p = st->d->idents + id;
	TypeId base = types[in->data_type].base;
	int own_fn = st->fn->param_annot && slot < st->fn->param_count
			&& (st->fn->param_annot[slot] & IR_PARAM_OWN_FN);
	uint32_t sym = !own_fn && type_kind(base) == TK_CLASS
			? class_destroy_sym(st->d, base) : NO_SYMBOL;

	p->owned = 1;
	p->release_sym = own ? st->fn->param_releases[slot]
			: st->fn->hoist_release_sym;
	if (sym != NO_SYMBOL) {
		p->inited = 1;
		p->destroy_sym = sym;
	} else if (!own_fn && type_kind(base) == TK_CLASS && types[base].has_vtable
			&& types[base].vtable_count) {
		p->inited = 1;
		p->dyn_destroy = 1;
	}
}

static void setup_class_param_ident (FnState *st, IRInstr *in, uint32_t k, int summary, TypeId cls)
{
	int32_t id = new_ident(st, IDENT_PARAM, k, in->dst);

	if (id < 0) return;
	st->sum.param_ids[in->target] = id;
	Ident *p = st->d->idents + id;

	p->cell_type = cls;
	p->destroy_sym = class_destroy_sym(st->d, type_repr(cls));
	(void)summary;
}

static void setup_params (FnState *st, int summary)
{
	st->param_n = st->fn->param_count;
	st->sum.param_ids = alloc_minus1(st->ir, st->param_n);
	st->param_regs = (uint32_t *)alloc_minus1(st->ir, st->param_n);
	if (summary) st->sum.param_pointee_ids = alloc_minus1(st->ir, st->param_n);
	uint32_t entry = cfg_entry_len(st->ir, st->fn);

	for (uint32_t k = 0; k < entry; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->op != IR_PARAM || in->dst == st->fn->sret) continue;
		if (in->target >= st->param_n) continue;
		st->param_regs[in->target] = in->dst;
		TypeId pt = TYPE_ERROR;
		uint32_t n8 = 0;
		if (fn_class_param_slot(st->ir, st->fn, in->target, &pt, &n8) && n8) {
			setup_class_param_ident(st, in, k, summary, pt);
			continue;
		}
		if (type_kind(in->data_type) != TK_PTR) continue;
		setup_param_ident(st, in, k, summary);
	}
}

static void setup_ret (FnState *st)
{
	uint32_t ret = fn_ret_node(st->ir, st->fn);
	uint32_t n = 1;

	st->summary = 1;
	if (ret == NO_NODE) n = 0;
	else for (uint32_t c = st->ir->ast->nodes[ret].child; c != NO_NODE;
			c = st->ir->ast->nodes[c].next_bro) n++;
	st->sum.ret_n = n;
	st->sum.ret_ids = alloc_minus1(st->ir, n ? n : 1);
	st->sum.ret_borrowed = alloc_bytes(st->ir, n ? n : 1);
	st->sum.ret_may_null = alloc_bytes(st->ir, n ? n : 1);
	st->sum.ret_pointee_ids = alloc_minus1(st->ir, n ? n : 1);
	st->sum.ret_dsym = alloc_bytes(st->ir, sizeof(uint32_t) * (n ? n : 1));
	st->sum.ret_dsym_state = alloc_bytes(st->ir, n ? n : 1);
	st->sum.ret_offs = alloc_bytes(st->ir, sizeof(uint32_t) * (n ? n : 1));
	for (uint32_t i = 0; i < n; i++)
		st->sum.ret_offs[i] = ret_off(st->ir, ret, i);
}

static uint8_t ident_effect (const Ident *p)
{
	if (p->may_released) return IR_EFFECT_MAYBE_RELEASED;
	if (p->escaped) return IR_EFFECT_ESCAPE;
	if (p->released) return IR_EFFECT_RELEASED;
	if (p->dropped) return IR_EFFECT_DROPPED;
	if (p->inited) return IR_EFFECT_REINIT;
	return IR_EFFECT_NONE;
}

static uint8_t ret_effect_from (FnState *st, int32_t id, const char **release)
{
	if (id < 0) return IR_RET_NONE;
	Ident *p = st->d->idents + id;

	if (p->kind != IDENT_HEAP || !p->owned) return IR_RET_NONE;
	if (p->inited && p->destroy_sym != NO_SYMBOL) return IR_RET_DELETE;
	*release = p->release_sym;
	return IR_RET_RELEASE;
}

static int write_slot_release (FnState *st, uint32_t i, const char *release)
{
	IRFn *fn = st->fn;

	if (st->sum.ret_n > 1 && !fn->ret_releases)
		fn->ret_releases = arena_alloc(st->root_arena, sizeof(char *) * st->sum.ret_n);
	const char **slot = st->sum.ret_n > 1 ? fn->ret_releases + i : &fn->ret_release;

	if (*slot == release) return 0;
	*slot = release;
	return 1;
}

static int pointee_ptr_like (TypeId t)
{
	switch (type_kind(type_repr(t)))
	{
	case TK_PTR: case TK_SLICE: case TK_ARRAY: return 1;
	default: return 0;
	}
}

static void ensure_param_cells_inf (FnState *st, IRFn *fn)
{
	if (!fn->param_pointee_written) {
		uint32_t nw = fn->param_count ? fn->param_count : 1;

		fn->param_pointee_written = arena_alloc(st->root_arena, nw);
		memset(fn->param_pointee_written, 0, nw);
	}
	if (fn->param_cell) return;
	uint32_t n = fn->param_count ? fn->param_count : 1;

	fn->param_cell = arena_alloc(st->root_arena, n);
	fn->param_cell_type = arena_alloc(st->root_arena, sizeof(TypeId) * n);
	fn->param_cell_release = arena_alloc(st->root_arena, sizeof(char *) * n);
	memset(fn->param_cell, 0, n);
	memset(fn->param_cell_type, 0, sizeof(TypeId) * n);
	memset(fn->param_cell_release, 0, sizeof(char *) * n);
}

static void ensure_ret_cells_inf (FnState *st, IRFn *fn, uint32_t n)
{
	if (fn->ret_cell) return;
	fn->ret_cell = arena_alloc(st->root_arena, n ? n : 1);
	fn->ret_cell_release = arena_alloc(st->root_arena, sizeof(char *) * (n ? n : 1));
	memset(fn->ret_cell, 0, n ? n : 1);
	memset(fn->ret_cell_release, 0, sizeof(char *) * (n ? n : 1));
}

static int infer_param_cell_write (IRFn *fn, uint32_t slot, Ident *p, TypeId pointee)
{
	uint8_t kind = 0;
	const char *rel = NULL;

	if (p->released) kind = 1;
	else if (p->dropped) kind = 4;
	else if (p->owned && !p->escaped && !p->dropped) {
		kind = 2;
		rel = p->release_sym;
	} else return 0;
	int changed = fn->param_cell[slot] != kind;
	fn->param_cell[slot] = kind;
	if (kind == 2) {
		if (fn->param_cell_type[slot] != pointee) {
			fn->param_cell_type[slot] = pointee;
			changed = 1;
		}
		if (fn->param_cell_release[slot] != rel) {
			fn->param_cell_release[slot] = rel;
			changed = 1;
		}
	}
	return changed;
}

static int infer_param_cell_slot (FnState *st, uint32_t slot)
{
	IRFn *fn = st->fn;
	int32_t id = st->sum.param_pointee_ids[slot];
	uint32_t reg = st->param_regs[slot];

	if (id < 0 || reg >= st->nn) return 0;
	TypeId t = fn->reg_types[reg];

	if (type_kind(t) != TK_PTR) return 0;
	TypeId pointee = types[t].base;

	if (!pointee_ptr_like(pointee) && type_kind(type_repr(pointee)) != TK_CLASS)
		return 0;
	Ident *p = st->d->idents + id;

	ensure_param_cells_inf(st, fn);
	uint8_t written = p->owned && !p->escaped && !p->dropped && !p->released;

	if (fn->param_pointee_written[slot] != written) {
		fn->param_pointee_written[slot] = written;
		return 1;
	}
	if (fn->param_annot && slot < fn->param_count
			&& (fn->param_annot[slot] & IR_PARAM_CELL)) return 0;
	return infer_param_cell_write(fn, slot, p, pointee);
}

static int infer_param_cells (FnState *st)
{
	int changed = 0;

	if (!st->sum.param_pointee_ids || !st->param_regs) return 0;
	for (uint32_t slot = 0; slot < st->param_n; slot++)
		changed |= infer_param_cell_slot(st, slot);
	return changed;
}
static uint8_t ret_join_effect (FnState *st, uint32_t slot, int pointee, const char **release)
{
	int64_t *list = pointee ? st->sum.ret_plist : st->sum.ret_list;
	uint32_t n = pointee ? st->sum.ret_plist_n : st->sum.ret_list_n;
	uint8_t eff = IR_RET_NONE;
	const char *rel = NULL;
	int seen = 0;

	for (uint32_t k = 0; k < n; k++) {
		int32_t id;
		const char *r2 = NULL;
		uint8_t e2;

		if ((uint32_t)(list[k] >> 32) != slot + 1) continue;
		id = (int32_t)(uint32_t)list[k];
		if (id < 0) return IR_RET_NONE;
		e2 = ret_effect_from(st, id, &r2);
		if (e2 == IR_RET_NONE) return IR_RET_NONE;
		if (!seen) {
			eff = e2;
			rel = r2;
			seen = 1;
		} else if (e2 != eff || !release_same(rel, r2)) return IR_RET_NONE;
	}
	if (!seen) return IR_RET_NONE;
	*release = rel;
	return eff;
}

static int ret_cell_infer (FnState *st, uint32_t i, TypeId t, int32_t pid, int *changed)
{
	IRFn *fn = st->fn;
	const char *rel = NULL;

	if (type_kind(type_repr(t)) != TK_PTR
			|| !pointee_ptr_like(types[type_repr(t)].base))
		return 0;
	if (pid >= 0) {
		Ident *p = st->d->idents + pid;

		if (!p->owned || p->escaped || p->released || p->dropped) return 0;
		rel = p->release_sym;
	} else if (pid == -2) {
		uint8_t peff = ret_join_effect(st, i, 1, &rel);

		if (peff != IR_RET_RELEASE && peff != IR_RET_DELETE) return 0;
	} else return 0;
	ensure_ret_cells_inf(st, fn, st->sum.ret_n > 1 ? st->sum.ret_n : 1);
	if (!fn->ret_cell[i]) {
		fn->ret_cell[i] = 1;
		*changed = 1;
	}
	if (fn->ret_cell_release[i] != rel) {
		fn->ret_cell_release[i] = rel;
		*changed = 1;
	}
	return 1;
}

static uint8_t ret_slot_effect (FnState *st, uint32_t i, TypeId t, int inferred, const char **release)
{
	if (inferred) return IR_RET_NONE;
	if (type_kind(t) == TK_CLASS) {
		if (st->sum.ret_ids[i] == RET_CONFLICT) return IR_RET_NONE;
		if (st->sum.ret_borrowed && st->sum.ret_borrowed[i])
			return IR_RET_NONE;
		if (st->sum.ret_n == 1 || st->sum.ret_ids[i] >= 0)
			return IR_RET_DROP;
		return IR_RET_NONE;
	}
	if (st->sum.ret_ids[i] >= 0) return ret_effect_from(st, st->sum.ret_ids[i], release);
	if (st->sum.ret_ids[i] == RET_CONFLICT) return ret_join_effect(st, i, 0, release);
	return IR_RET_NONE;
}

typedef struct RetDeferInfo {
	uint32_t count;
	uint32_t leader_ir;
	int any_cond;
	int any_direct;
	int releases_body;
	const char *direct;
} RetDeferInfo;

static void ret_defer_scan (FnState *st, uint32_t slot, RetDeferInfo *info)
{
	memset(info, 0, sizeof(*info));
	info->leader_ir = NO_REG;
	for (uint32_t s = 0; s < st->defer_n; s++) {
		uint32_t ir_idx = st->defer_list[s];
		IRDefer *df = st->ir->defers + ir_idx;

		if (!df->smart || !df->returns_value || df->ret_slot != slot) continue;
		info->count++;
		if (info->leader_ir == NO_REG || ir_idx < info->leader_ir)
			info->leader_ir = ir_idx;
		if (df->conditional) info->any_cond = 1;
		if (df->direct_release) {
			info->any_direct = 1;
			info->direct = df->direct_release;
		}
		if (df->body_releases || df->body_drops || df->body_escapes)
			info->releases_body = 1;
	}
}

static void write_ret_pre (FnState *st, uint32_t i, const char *pre, int *changed)
{
	IRFn *fn = st->fn;
	uint32_t n = st->sum.ret_n ? st->sum.ret_n : 1;

	if (!pre) {
		if (fn->ret_pre_releases && fn->ret_pre_releases[i]) {
			fn->ret_pre_releases[i] = NULL;
			*changed = 1;
		}
		return;
	}
	if (!fn->ret_pre_releases) {
		fn->ret_pre_releases = arena_alloc(st->root_arena, sizeof(char *) * n);
		for (uint32_t j = 0; j < n; j++) fn->ret_pre_releases[j] = NULL;
		*changed = 1;
	}
	const char *old = fn->ret_pre_releases[i];

	if (!old || strcmp(old, pre) != 0) {
		fn->ret_pre_releases[i] = pre;
		*changed = 1;
	}
}

static void write_ret_may_null (FnState *st, IRFn *fn, uint32_t i, int *changed)
{
	if (!st->sum.ret_may_null || !st->sum.ret_may_null[i]) return;
	if (!fn->ret_may_null) {
		fn->ret_may_null = arena_alloc(st->root_arena,
				st->sum.ret_n > 1 ? st->sum.ret_n : 1);
		memset(fn->ret_may_null, 0, st->sum.ret_n > 1 ? st->sum.ret_n : 1);
	}
	if (!fn->ret_may_null[i]) {
		fn->ret_may_null[i] = 1;
		*changed = 1;
	}
}

static void write_ret_destroy_sym (FnState *st, uint32_t i, int *changed)
{
	IRFn *fn = st->fn;

	if (!st->sum.ret_dsym_state || st->sum.ret_dsym_state[i] == 0) return;
	if (!fn->ret_destroy_syms) {
		uint32_t n = st->sum.ret_n ? st->sum.ret_n : 1;

		fn->ret_destroy_syms = arena_alloc(st->root_arena, sizeof(uint32_t) * n);
		for (uint32_t j = 0; j < n; j++) fn->ret_destroy_syms[j] = NO_SYMBOL;
	}
	uint32_t want = st->sum.ret_dsym_state[i] == 1
			? st->sum.ret_dsym[i] : NO_SYMBOL;

	if (fn->ret_destroy_syms[i] != want) {
		fn->ret_destroy_syms[i] = want;
		*changed = 1;
	}
}

static const char *ret_defer_syn_name (FnState *st, uint32_t ir_idx)
{
	IRDefer *df = st->ir->defers + ir_idx;
	char *raw = defer_syn_name(st->d, ir_idx, df);
	size_t len = strlen(raw);
	char *copy = arena_alloc(st->root_arena, len + 1);

	memcpy(copy, raw, len + 1);
	return copy;
}

static void ret_mark_new_defers (FnState *st, uint32_t slot, int use_new, int *changed)
{
	for (uint32_t s = 0; s < st->defer_n; s++) {
		IRDefer *df = st->ir->defers + st->defer_list[s];

		if (!df->smart || !df->returns_value || df->ret_slot != slot) continue;
		if (df->early_exec) {
			df->early_exec = 0;
			*changed = 1;
		}
		if (df->new_pre != use_new) {
			df->new_pre = (uint8_t)use_new;
			*changed = 1;
		}
		if (use_new && !df->conditional) {
			df->conditional = 1;
			*changed = 1;
		}
	}
}

static void ret_apply_defer_effect (FnState *st, TypeId t, const RetDeferInfo *info, uint8_t *eff, const char **release, const char **pre)
{
	TypeKind tk = type_kind(type_repr(t));

	if (info->any_direct && info->count == 1) {
		*eff = IR_RET_RELEASE;
		*release = info->direct;
	} else if (info->releases_body || (tk != TK_PTR && tk != TK_CLASS)) {
		*eff = IR_RET_RELEASE;
		*release = ret_defer_syn_name(st, info->leader_ir);
	} else *pre = ret_defer_syn_name(st, info->leader_ir);
}

static void write_ret_slot_result (FnState *st, uint32_t i, uint8_t eff, const char *release, int *changed)
{
	IRFn *fn = st->fn;

	if (st->sum.ret_n == 1) {
		if (fn->ret_effect != eff) {
			fn->ret_effect = eff;
			*changed = 1;
		}
		*changed |= write_slot_release(st, i, release);
		return;
	}
	if (!fn->ret_effects) {
		fn->ret_effects = arena_alloc(st->root_arena, st->sum.ret_n);
		memset(fn->ret_effects, IR_RET_NONE, st->sum.ret_n);
		fn->ret_count = (uint8_t)st->sum.ret_n;
		*changed = 1;
	}
	if (fn->ret_effects[i] != eff) {
		fn->ret_effects[i] = eff;
		*changed = 1;
	}
	*changed |= write_slot_release(st, i, release);
}

static int write_ret_elems (FnState *st)
{
	IRFn *fn = st->fn;
	SummaryState *sum = &st->sum;
	int changed = fn->ret_elem_count != sum->relem_n;

	for (uint32_t i = 0; !changed && i < sum->relem_n; i++)
		if (fn->ret_elem_slot[i] != sum->relem_slot[i]
				|| fn->ret_elem_off[i] != sum->relem_off[i]
				|| fn->ret_elem_type[i] != sum->relem_type[i]
				|| fn->ret_elem_destroy[i] != sum->relem_destroy[i]
				|| fn->ret_elem_release[i] != sum->relem_release[i])
			changed = 1;
	if (!changed) return 0;
	uint32_t n = sum->relem_n ? sum->relem_n : 1;

	fn->ret_elem_slot = arena_alloc(st->root_arena, n);
	fn->ret_elem_off = arena_alloc(st->root_arena, sizeof(int64_t) * n);
	fn->ret_elem_type = arena_alloc(st->root_arena, sizeof(TypeId) * n);
	fn->ret_elem_destroy = arena_alloc(st->root_arena, sizeof(uint32_t) * n);
	fn->ret_elem_release = arena_alloc(st->root_arena, sizeof(char *) * n);
	for (uint32_t i = 0; i < sum->relem_n; i++) {
		fn->ret_elem_slot[i] = sum->relem_slot[i];
		fn->ret_elem_off[i] = sum->relem_off[i];
		fn->ret_elem_type[i] = sum->relem_type[i];
		fn->ret_elem_destroy[i] = sum->relem_destroy[i];
		fn->ret_elem_release[i] = sum->relem_release[i];
	}
	fn->ret_elem_count = sum->relem_n;
	return 1;
}

static int write_ret_effects (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	for (uint32_t i = 0; i < st->sum.ret_n; i++) {
		TypeId t = fn_ret_type_at(st->ir, fn, i);

		write_ret_may_null(st, fn, i, &changed);
		if (fn->ret_annot && i < (fn->ret_count > 1 ? fn->ret_count : 1)
				&& fn->ret_annot[i]) continue;
		int32_t pid = st->sum.ret_pointee_ids ? st->sum.ret_pointee_ids[i] : -1;
		int inferred_cell = ret_cell_infer(st, i, t, pid, &changed);
		RetDeferInfo info;

		ret_defer_scan(st, i, &info);
		int is_class = type_kind(type_repr(t)) == TK_CLASS;
		int use_new = info.count && (info.any_cond || is_class);

		if (info.count) ret_mark_new_defers(st, i, use_new, &changed);
		const char *release = NULL;
		uint8_t eff = ret_slot_effect(st, i, t, inferred_cell, &release);
		const char *pre = NULL;

		if (info.count && !use_new)
			ret_apply_defer_effect(st, t, &info, &eff, &release, &pre);
		if (use_new) pre = NULL;
		write_ret_pre(st, i, pre, &changed);
		write_ret_destroy_sym(st, i, &changed);
		write_ret_slot_result(st, i, eff, release, &changed);
	}
	changed |= write_ret_elems(st);
	return changed;
}

static void warn_contract (FnState *st, ASTNode *pn, uint32_t slot, uint8_t inferred)
{
	IRFn *fn = st->fn;
	uint8_t ann = fn->param_effects[slot];
	const char *rel = fn->param_releases ? fn->param_releases[slot] : NULL;
	const char *def = st->ir->dealloc_fn != NO_REG
			? st->ir->fns[st->ir->dealloc_fn].sym : "free";

	if (rel || ann == inferred || (pn->len && pn->str && pn->str[0] == '_')) return;
	if (ann == IR_EFFECT_NONE && inferred == IR_EFFECT_ESCAPE)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'borrow' but the value escapes",
				(int)pn->len, pn->str, (int)fn->len, fn->name);
	else if (ann == IR_EFFECT_NONE)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'borrow' but the body %s it",
				(int)pn->len, pn->str, (int)fn->len, fn->name,
				inferred == IR_EFFECT_DROPPED ? "drops" : "releases");
	else if (rel && strcmp(rel, def) != 0)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'own(%s)' but the body does not release it",
				(int)pn->len, pn->str, (int)fn->len, fn->name, rel);
	else if (rel)
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'own' but the body does not release it",
				(int)pn->len, pn->str, (int)fn->len, fn->name);
	else
		error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared 'consume' but the body does not release it",
				(int)pn->len, pn->str, (int)fn->len, fn->name);
}

static int param_is_slice_like (ASTNode *pn, int is_vararg)
{
	if (is_vararg) return 1;
	return type_kind(type_repr(pn->data_type)) == TK_SLICE;
}

static int param_pointee_eff (FnState *st, uint32_t slot, uint8_t *eff)
{
	IRFn *fn = st->fn;

	if (!fn->param_pointee_inferred || slot >= fn->effect_count) return 0;
	if (fn->param_pointee_inferred[slot] == 0xFF) return 0;
	*eff = fn->param_pointee_inferred[slot];
	return 1;
}

static void warn_contract_cell (FnState *st, ASTNode *pn, uint32_t slot, int cell_kind, uint8_t eff)
{
	IRFn *fn = st->fn;
	int is_ref = (pn->flags & NODE_FLAG_REF_LOWERED) != 0;

	fn->param_annot[slot] |= IR_PARAM_WARNED2;
	if (pn->len && pn->str && pn->str[0] == '_') return;
	if (cell_kind == 3)
		error_report(st->d->sema->err, ERR_WARNING,
				(ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared '%s'"
				" but the body %s the pointee",
				(int)pn->len, pn->str, (int)fn->len, fn->name,
				is_ref ? "&borrow" : "ptr borrow",
				eff == IR_EFFECT_ESCAPE ? "escapes"
				: (eff == IR_EFFECT_RELEASED ? "releases" : "drops"));
	else
		error_report(st->d->sema->err, ERR_WARNING,
				(ErrorLoc){ pn->line, pn->col, 1 },
				"parameter '%.*s' of '%.*s' is declared '%s'"
				" but the body does not release the pointee",
				(int)pn->len, pn->str, (int)fn->len, fn->name,
				is_ref ? "&consume" : "ptr consume");
}

static void check_contract_cell (FnState *st, ASTNode *pn, uint32_t slot)
{
	IRFn *fn = st->fn;
	uint8_t annot = fn->param_annot[slot];
	int is_ref = (pn->flags & NODE_FLAG_REF_LOWERED) != 0;
	int ref_borrow = is_ref && (annot & IR_PARAM_ANNOTATED)
			&& !(annot & IR_PARAM_CELL);
	int cell_kind = fn->param_cell ? fn->param_cell[slot] : 0;

	if (ref_borrow) cell_kind = 3;
	if (!((annot & IR_PARAM_CELL) || ref_borrow)) return;
	if (annot & IR_PARAM_WARNED2) return;
	if (cell_kind != 1 && cell_kind != 3) return;
	uint8_t eff = 0;

	if (!param_pointee_eff(st, slot, &eff)) {
		if (cell_kind != 1) return;
		eff = IR_EFFECT_NONE;
	}
	if (cell_kind == 3 && eff == IR_EFFECT_NONE) return;
	if (cell_kind == 1 && eff != IR_EFFECT_NONE) return;
	warn_contract_cell(st, pn, slot, cell_kind, eff);
}

static void check_contract_param (FnState *st, ASTNode *pn, uint32_t slot, int is_vararg)
{
	IRFn *fn = st->fn;

	if ((pn->flags & NODE_FLAG_SELF) || slot >= fn->param_count
			|| !fn->param_annot)
		return;
	if (param_is_slice_like(pn, is_vararg)) {
		uint8_t eff = IR_EFFECT_NONE;

		if ((fn->param_annot[slot] & IR_PARAM_ANNOTATED)
				&& !(fn->param_annot[slot] & IR_PARAM_WARNED)) {
			param_pointee_eff(st, slot, &eff);
			fn->param_annot[slot] |= IR_PARAM_WARNED;
			warn_contract(st, pn, slot, eff);
		}
		check_contract_cell(st, pn, slot);
		return;
	}
	if ((fn->param_annot[slot] & IR_PARAM_ANNOTATED)
			&& !(fn->param_annot[slot] & IR_PARAM_WARNED)) {
		fn->param_annot[slot] |= IR_PARAM_WARNED;
		if (fn->param_inferred && slot < fn->effect_count
				&& fn->param_inferred[slot] != 0xFF)
			warn_contract(st, pn, slot, fn->param_inferred[slot]);
	}
	check_contract_cell(st, pn, slot);
}

static const char *contract_defer_expl (FnState *st, IRDefer *df, int *is_param)
{
	IRFn *fn = st->fn;
	const char *expl = NULL;

	*is_param = 0;
	if (st->param_regs && fn->param_releases)
		for (uint32_t pslot = 0; pslot < st->param_n && pslot < fn->param_count; pslot++)
			if (st->param_regs[pslot] == df->var_reg && fn->param_releases[pslot]) {
				expl = fn->param_releases[pslot];
				*is_param = 1;
			}
	if (!expl && fn->ret_annot && df->ret_slot < (fn->ret_count > 1 ? fn->ret_count : 1)
			&& fn->ret_annot[df->ret_slot])
		expl = fn->ret_count > 1
				? (fn->ret_releases ? fn->ret_releases[df->ret_slot] : NULL)
				: fn->ret_release;
	return expl;
}

static void check_contract_defer (FnState *st, uint32_t idx)
{
	IRFn *fn = st->fn;
	IRDefer *df = st->ir->defers + idx;
	int is_param = 0;

	if (!df->smart || !df->returns_value || df->warned) return;
	const char *deduced = defer_release_name(st->d, idx);
	if (!deduced) deduced = defer_syn_name(st->d, idx, df);
	if (!deduced) return;
	const char *expl = contract_defer_expl(st, df, &is_param);
	if (!expl || strcmp(expl, deduced) == 0) return;
	df->warned = 1;
	if (df->var_name && df->var_name[0] == '_') return;

	if (is_param) error_report(st->d->sema->err, ERR_WARNING,
			(ErrorLoc){ df->line, df->col, df->var_len },
			"parameter '%.*s' of '%.*s' is declared 'own(%s)'"
			" but a 'defer (%.*s)' releases it with '%s'",
			(int)df->var_len, df->var_name, (int)fn->len, fn->name, expl,
			(int)df->var_len, df->var_name, deduced);
	else error_report(st->d->sema->err, ERR_WARNING,
			(ErrorLoc){ df->line, df->col, df->var_len },
			"return of '%.*s' is declared 'own(%s)'"
			" but a 'defer (%.*s)' releases it with '%s'",
			(int)fn->len, fn->name, expl,
			(int)df->var_len, df->var_name, deduced);
}

static void check_contracts (FnState *st)
{
	IRFn *fn = st->fn;
	uint32_t slot = 0;

	if (fn->decl == NO_NODE || fn->decl >= st->ir->ast->count)
		return;
	ASTNode *args = st->ir->ast->nodes + st->ir->ast->nodes[fn->decl].child;

	for (uint32_t p = args->child; p != NO_NODE; p = st->ir->ast->nodes[p].next_bro) {
		ASTNode *pn = st->ir->ast->nodes + p;
		uint32_t eight = struct_eightbytes(pn->data_type);
		int is_va = (args->flags & NODE_FLAG_VARARG_TYPED)
			&& st->ir->ast->nodes[p].next_bro == NO_NODE;

		check_contract_param(st, pn, slot, is_va);
		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
	}
	for (uint32_t s = 0; s < st->defer_n; s++)
		check_contract_defer(st, st->defer_list[s]);
}

static void setup_contract_defers (FnState *st)
{
	IR *ir = st->ir;
	uint32_t n = 0;

	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].fn == st->fidx) n++;
	if (!n) return;
	st->defer_list = alloc_bytes(ir, sizeof(uint32_t) * n);
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].fn == st->fidx)
			st->defer_list[st->defer_n++] = i;
}

static void check_one_contracts (Destroyer *d, uint32_t f)
{
	IRFn *fn = d->ir->fns + f;

	FnState st;
	memset(&st, 0, sizeof(st));
	st.d = d;
	st.ir = d->ir;
	st.fn = fn;
	st.fidx = f;
	st.start = fn->start;
	st.count = fn->count;
	st.nn = fn->reg_count;
	st.root_arena = d->ir->arena;
	arena_init(&st.scratch);
	d->ir->arena = &st.scratch;
	setup_params(&st, 1);
	setup_contract_defers(&st);
	check_contracts(&st);
	d->ir->arena = st.root_arena;
	arena_destroy(&st.scratch);
}

void check_all_contracts (Destroyer *d)
{
	for (uint32_t f = 0; f < d->ir->fn_count; f++)
		if (summarizable(d, f)) check_one_contracts(d, f);
}

static int write_field_records (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = fn->field_rec_count != st->sum.frec_n;
	uint32_t n = st->sum.frec_n ? st->sum.frec_n : 1;

	if (!changed)
		for (uint32_t i = 0; i < st->sum.frec_n; i++)
			if (fn->field_rec_kind[i] != st->sum.frec_kind[i]
					|| fn->field_rec_slot[i] != st->sum.frec_slot[i]
					|| fn->field_rec_off[i] != st->sum.frec_off[i]
					|| fn->field_rec_type[i] != st->sum.frec_type[i])
				changed = 1;
	if (!changed) return 0;
	fn->field_rec_kind = arena_alloc(st->root_arena, sizeof(uint8_t) * n);
	fn->field_rec_slot = arena_alloc(st->root_arena, sizeof(uint32_t) * n);
	fn->field_rec_off = arena_alloc(st->root_arena, sizeof(int64_t) * n);
	fn->field_rec_type = arena_alloc(st->root_arena, sizeof(TypeId) * n);
	fn->field_rec_release = arena_alloc(st->root_arena, sizeof(char *) * n);
	fn->field_rec_destroy = arena_alloc(st->root_arena, sizeof(uint32_t) * n);
	for (uint32_t i = 0; i < st->sum.frec_n; i++) {
		fn->field_rec_kind[i] = st->sum.frec_kind[i];
		fn->field_rec_slot[i] = st->sum.frec_slot[i];
		fn->field_rec_off[i] = st->sum.frec_off[i];
		fn->field_rec_type[i] = st->sum.frec_type[i];
		fn->field_rec_release[i] = st->sum.frec_release[i];
		fn->field_rec_destroy[i] = st->sum.frec_destroy[i];
	}
	fn->field_rec_count = st->sum.frec_n;
	return 1;
}

static int write_ret_alias (FnState *st)
{
	IRFn *fn = st->fn;
	int alias_ok = 0;
	uint16_t alias_arg = 0;

	if (st->sum.ret_n == 1 && st->sum.ret_ids && st->sum.ret_ids[0] >= 0)
		for (uint32_t slot = 0; slot < st->param_n; slot++)
			if (st->sum.param_ids[slot] == st->sum.ret_ids[0]) {
				alias_ok = 1;
				alias_arg = (uint16_t)slot;
			}
	int changed = alias_ok != fn->ret_alias_valid
			|| (alias_ok && alias_arg != fn->ret_alias_arg);

	fn->ret_alias_valid = (uint8_t)alias_ok;
	fn->ret_alias_arg = alias_arg;
	return changed;
}

static void ensure_param_inferred (FnState *st)
{
	IRFn *fn = st->fn;
	uint32_t n = fn->effect_count ? fn->effect_count : 1;

	if (!fn->param_inferred) {
		fn->param_inferred = arena_alloc(st->root_arena, n);
		memset(fn->param_inferred, 0xFF, n);
	}
	if (!fn->param_pointee_inferred) {
		fn->param_pointee_inferred = arena_alloc(st->root_arena, n);
		memset(fn->param_pointee_inferred, 0xFF, n);
	}
}

static int write_param_effects (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	ensure_param_inferred(st);
	for (uint32_t slot = 0; slot < fn->effect_count; slot++) {
		uint8_t eff = IR_EFFECT_NONE;
		int tracked = slot < st->param_n && st->sum.param_ids
				&& st->sum.param_ids[slot] >= 0;

		if (tracked)
			eff = ident_effect(st->d->idents + st->sum.param_ids[slot]);
		if (fn->ret_alias_valid && slot == fn->ret_alias_arg) {
			TypeId pt = TYPE_ERROR;
			uint32_t n8 = 0;

			if (!(fn_class_param_slot(st->ir, st->fn, slot, &pt, &n8) && n8))
				eff = IR_EFFECT_ESCAPE;
		}
		if (fn->hoist_escape_valid && slot == fn->hoist_escape_arg)
			eff = IR_EFFECT_ESCAPE;
		if (tracked && fn->param_inferred[slot] != eff) {
			fn->param_inferred[slot] = eff;
			changed = 1;
		}
		if (fn->param_annot && slot < fn->param_count
				&& (fn->param_annot[slot] & IR_PARAM_ANNOTATED)) continue;
		if (fn->param_effects[slot] != eff) {
			fn->param_effects[slot] = eff;
			changed = 1;
		}
	}
	return changed;
}

static int write_pointee_inferred (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	if (!fn->param_pointee_inferred) return 0;
	for (uint32_t slot = 0; slot < fn->effect_count; slot++) {
		uint8_t eff = IR_EFFECT_NONE;
		int tracked = slot < st->param_n && st->sum.param_pointee_ids
				&& st->sum.param_pointee_ids[slot] >= 0;

		if (!tracked) continue;
		Ident *p = st->d->idents + st->sum.param_pointee_ids[slot];

		if (p->may_released) eff = IR_EFFECT_MAYBE_RELEASED;
		else if (p->escaped) eff = IR_EFFECT_ESCAPE;
		else if (p->released) eff = IR_EFFECT_RELEASED;
		else if (p->dropped) eff = IR_EFFECT_DROPPED;
		if (fn->param_pointee_inferred[slot] != eff) {
			fn->param_pointee_inferred[slot] = eff;
			changed = 1;
		}
	}
	return changed;
}

static int32_t vararg_param_slot (FnState *st)
{
	IRFn *fn = st->fn;

	if (fn->decl == NO_NODE || fn->decl >= st->ir->ast->count) return -1;
	ASTNode *args = st->ir->ast->nodes + st->ir->ast->nodes[fn->decl].child;

	if (!(args->flags & NODE_FLAG_VARARG_TYPED)) return -1;
	uint32_t slot = 0;

	for (uint32_t p = args->child; p != NO_NODE;
			p = st->ir->ast->nodes[p].next_bro) {
		ASTNode *pn = st->ir->ast->nodes + p;
		uint32_t eight = struct_eightbytes(pn->data_type);

		if (st->ir->ast->nodes[p].next_bro == NO_NODE) return (int32_t)slot;
		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
	}
	return -1;
}

static void write_vararg_effect (FnState *st)
{
	IRFn *fn = st->fn;

	if (!fn->has_vararg_effect && fn->decl != NO_NODE
			&& fn->decl < st->ir->ast->count) {
		ASTNode *args = st->ir->ast->nodes + st->ir->ast->nodes[fn->decl].child;

		if (args->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
			fn->vararg_effect = fn->is_extern ? IR_EFFECT_NONE : IR_EFFECT_ESCAPE;
			fn->has_vararg_effect = 1;
		}
	}
	if (fn->is_extern || !fn->has_vararg_effect || !fn->param_annot) return;
	int32_t slot = vararg_param_slot(st);

	if (slot < 0 || (uint32_t)slot >= fn->param_count) return;
	if (!(fn->param_annot[slot] & (IR_PARAM_ANNOTATED | IR_PARAM_CELL))) return;
	uint8_t eff = 0;

	if (!param_pointee_eff(st, (uint32_t)slot, &eff)) return;
	fn->vararg_effect = eff;
}

static int write_summary (FnState *st)
{
	IRFn *fn = st->fn;
	int changed = 0;

	if (!fn->has_effects) {
		fn->effect_count = fn->param_count;
		fn->param_effects = arena_alloc(st->root_arena,
				fn->effect_count ? fn->effect_count : 1);
		memset(fn->param_effects, IR_EFFECT_NONE,
				fn->effect_count ? fn->effect_count : 1);
		fn->has_effects = 1;
		changed = 1;
	}
	changed |= write_ret_alias(st);
	changed |= write_param_effects(st);
	changed |= write_pointee_inferred(st);
	write_vararg_effect(st);
	return write_ret_effects(st) | infer_param_cells(st) | write_field_records(st) | changed;
}
static void seed_body_block (FnState *st, uint32_t slot, uint32_t b)
{
	BlockState *bs = st->bs + b;

	ensure_block(st, b);
	memcpy(bs->in, st->snap_regs[slot], sizeof(Repr) * st->nn);
	memcpy(bs->in_use, st->snap_use[slot], sizeof(uint32_t) * st->nn);
	memcpy(bs->in_root, st->snap_roots[slot], sizeof(int32_t) * st->nn);
	memcpy(bs->in_cells, st->snap_cells[slot], sizeof(Cell) * st->snap_ncell[slot]);
	bs->in_ncell = st->snap_ncell[slot];
}

static void defer_body_capture (FnState *st, IRDefer *df, uint32_t slot)
{
	if (st->snap_ident[slot] < 0) return;
	Ident *p = st->d->idents + st->snap_ident[slot];

	df->body_releases = p->released;
	df->body_drops = p->dropped;
	df->body_escapes = p->escaped;
}

static void defer_body_reset (FnState *st, uint32_t slot)
{
	if (st->summary || st->snap_ident[slot] < 0) return;
	Ident *p = st->d->idents + st->snap_ident[slot];
	p->released = 0;
	p->escaped = 0;
}

static int defer_body_merge (FnState *st, uint32_t b, int *again)
{
	int merged = merge_in(st, b);

	if (merged < 0) return 0;
	*again |= merged;
	return 1;
}

static void defer_body_clear (FnState *st, uint32_t slot)
{
	if (st->snap_ident[slot] < 0) return;
	Ident *p = st->d->idents + st->snap_ident[slot];

	p->released = 0;
	p->escaped = 0;
	p->dropped = 0;
}

static void defer_body_last (FnState *st, IRDefer *df, uint32_t slot, uint32_t b)
{
	run_block_instrs(st, b);
	defer_body_capture(st, df, slot);
	block_exit(st, b);
}

static void analyze_defer_body_blocks (FnState *st, IRDefer *df, uint32_t slot, uint32_t b0, uint32_t b1)
{
	int again = 1;

	while (again) {
		again = 0;
		defer_body_clear(st, slot);
		for (uint32_t b = b0; b < b1; b++) {
			if (b == b0) seed_body_block(st, slot, b);
			else if (!defer_body_merge(st, b, &again)) continue;
			if (b == b1 - 1) defer_body_last(st, df, slot, b);
			else run_block(st, b);
			again |= save_out(st, b);
			st->processed[b] = 1;
		}
	}
}

static void analyze_defer_body (FnState *st, uint32_t slot)
{
	IRDefer *df = st->ir->defers + st->defer_list[slot];

	if (!st->snap_done[slot] || !df->body_count) return;
	uint32_t rel = df->body_start - st->start;

	if (rel >= st->count) return;
	uint32_t b0 = st->block_of[rel];
	uint32_t b1 = st->block_of[rel + df->body_count - 1] + 1;

	defer_body_clear(st, slot);
	analyze_defer_body_blocks(st, df, slot, b0, b1);
	defer_body_reset(st, slot);
}

static void analyze_defer_bodies (FnState *st)
{
	if (!st->defer_n || st->d->defer_mode == DESTROY_BLOCK) return;
	int saved = st->record;

	st->record = 0;
	st->in_defer_body = 1;
	for (uint32_t s = 0; s < st->defer_n; s++) analyze_defer_body(st, s);
	st->in_defer_body = 0;
	st->record = saved;
}

static void analyze_cap_warn (Destroyer *d, uint32_t f, IRFn *fn)
{
	if (!d->cap_warned || f >= d->cap_warned_n || d->cap_warned[f]) return;
	uint16_t line = fn->decl != NO_NODE && fn->decl < d->ir->ast->count
			? d->ir->ast->nodes[fn->decl].line : 1;

	d->cap_warned[f] = 1;
	error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
			"function '%.*s' is too large for destruction analysis;"
			" automatic destruction skipped", (int)fn->len, fn->name);
}

static void analyze_setup_blocks (FnState *st)
{
	destroy_build_preds(st);
	for (uint32_t b = 0; b < st->block_n; b++) {
		uint32_t lo = st->cfg.blocks[b].start - st->start;
		uint32_t hi = lo + st->cfg.blocks[b].count;

		for (uint32_t k = lo; k < hi; k++) st->block_of[k] = b;
	}
	build_load_pos(st);
}

static void analyze_reset_defers (Destroyer *d, uint32_t f)
{
	for (uint32_t i = 0; i < d->ir->defer_count; i++) {
		if (d->ir->defers[i].fn != f) continue;
		d->ir->defers[i].fired = 0;
		d->ir->defers[i].snap_seen = 0;
		d->ir->defers[i].snap_id = NO_REG;
	}
}

static int analyze_run (FnState *st, int summary)
{
	IdentVol *vol = NULL;
	uint32_t vn = 0;

	analyze_setup_blocks(st);
	set_ret_class(st);
	setup_reg_names(st);
	setup_params(st, summary);
	scan_fnptrs(st);
	if (summary) setup_ret(st);
	if (!summary) analyze_reset_defers(st->d, st->fidx);
	if (!summary) vol = ident_vol_snap(st, &vn);
	solve_fn(st);
	analyze_defer_bodies(st);
	if (summary == 2) {
		write_field_records(st);
		return 0;
	}
	if (!summary) {
		ident_vol_restore(st, vol, vn);
		if (!st->d->skip_record || st->fidx == st->ir->init_fn) record_fn(st);
		return 0;
	}
	return write_summary(st);
}

int analyze_body (Destroyer *d, uint32_t f, int summary)
{
	IRFn *fn = d->ir->fns + f;

	FnState st;
	memset(&st, 0, sizeof(st));
	st.d = d;
	st.ir = d->ir;
	st.fn = fn;
	st.fidx = f;
	st.start = fn->start;
	st.count = fn->count;
	st.nn = fn->reg_count;
	st.insert_mark = d->insert_count;
	st.ident_mark = d->ident_count;
	st.root_arena = d->ir->arena;
	arena_init(&st.scratch);
	d->ir->arena = &st.scratch;
	setup_cfg_blocks(&st);
	int result;

	if (!alloc_states(&st)) {
		analyze_cap_warn(d, f, fn);
		result = 0;
	} else {
		setup_live(&st);
		result = analyze_run(&st, summary);
	}
	d->ir->arena = st.root_arena;
	arena_destroy(&st.scratch);
	return result;
}

int analyze_summary (Destroyer *d, uint32_t f)
{
	return analyze_body(d, f, 1);
}

