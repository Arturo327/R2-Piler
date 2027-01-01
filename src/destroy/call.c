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

static TypeId receiver_class_of (FnState *st, IRInstr *in)
{
	TypeId t = type_repr(st->fn->reg_types[in->dst]);
	TypeId fn = type_kind(t) == TK_PTR ? type_repr(types[t].base) : t;

	if (type_kind(fn) != TK_FN || !types[fn].param_count) return TYPE_ERROR;
	TypeId self = type_repr(types[fn].params[0]);

	if (type_kind(self) == TK_PTR) self = type_repr(types[self].base);
	self = type_canon(type_unconst_of(self));
	if (self >= type_count || type_kind(self) != TK_CLASS) return TYPE_ERROR;
	return self;
}

static int class_is_a (TypeId derived, TypeId base)
{
	for (int depth = 0; depth < type_count && derived != TYPE_ERROR; depth++) {
		derived = type_canon(type_unconst_of(derived));
		if (derived == base) return 1;
		if (derived >= type_count || type_kind(derived) != TK_CLASS) return 0;
		derived = types[derived].parent;
	}
	return 0;
}

static int fn_value_type (FnState *st, uint32_t reg)
{
	TypeId t = type_repr(st->fn->reg_types[reg]);

	if (type_kind(t) == TK_FN) return 1;
	return type_kind(t) == TK_PTR && type_kind(types[t].base) == TK_FN;
}

static int slot_source_of (FnState *st, IRInstr *slot, uint32_t at, uint32_t *vreg, int64_t *off)
{
	if (slot->op == IR_LD_PTR) { *vreg = slot->src1; *off = slot->imm64; return 1; }
	if (slot->op != IR_ADD || !(slot->src2 < st->nn)) return 0;
	int32_t cd = last_def_before(st, slot->src2, at);

	if (cd < 0) return 0;
	IRInstr *c = st->ir->instrs + st->start + (uint32_t)cd;

	if (c->op != IR_CONST) return 0;
	*vreg = slot->src1;
	*off = c->imm64;
	return 1;
}

static uint32_t vfunc_in_class (IR *ir, TypeId cls, uint32_t slot)
{
	AST *ast = ir->ast;

	for (int depth = 0; depth < type_count; depth++) {
		if (cls >= type_count) break;
		cls = type_canon(type_unconst_of(cls));
		if (cls >= type_count || type_kind(cls) != TK_CLASS) break;
		uint32_t decl = types[cls].decl;

		if (decl < ast->count) {
			for (uint32_t m = ast->nodes[decl].child; m != NO_NODE;
					m = ast->nodes[m].next_bro) {
				ASTNode *fn = ast->nodes + m;

				if (fn->type != NODE_FN_DEC || fn->vslot != slot) continue;
				if (fn->sym == NO_SYMBOL) continue;
				Symbol *s = ir->symtab->symbols + fn->sym;

				if (s->ir_id != NO_REG && s->ir_id < ir->fn_count)
					return s->ir_id;
			}
		}
		cls = types[cls].parent;
	}
	return NO_REG;
}

static uint32_t vdestroy_irfn (IR *ir, TypeId cls)
{
	uint32_t sym = ir_class_destroy_sym(ir, cls);

	if (sym == NO_SYMBOL || sym >= ir->symtab->count) return NO_REG;
	uint32_t id = ir->symtab->symbols[sym].ir_id;

	return id < ir->fn_count ? id : NO_REG;
}

static int vtable_one (FnState *st, IRInstr *in, TypeId cls, uint32_t slot, int *changed)
{
	uint32_t g = cls < st->ir->type_vt_cap ? st->ir->type_vt[cls] : NO_REG;

	if (g != NO_REG && g < st->ir->global_count) {
		IRGlobal *gl = st->ir->globals + g;

		if (!gl->is_extern && gl->table) {
			if (slot >= gl->table_count) return 1;
			if (gl->table[slot] != NO_REG)
				reg_add(st, in->dst, gl->table[slot], changed);
			return 0;
		}
	}
	uint32_t f = slot == 0 ? vdestroy_irfn(st->ir, cls)
			: vfunc_in_class(st->ir, cls, slot);

	if (f == NO_REG) return 1;
	reg_add(st, in->dst, f, changed);
	return 0;
}

static int vtable_step (FnState *st, IRInstr *in, uint32_t k, int *changed)
{
	if (!(in->dst < st->nn) || !fn_value_type(st, in->dst)) return 0;
	int32_t d = last_def_before(st, in->src1, k);

	if (d < 0) return 0;
	IRInstr *slot = st->ir->instrs + st->start + (uint32_t)d;
	uint32_t vreg = NO_REG;
	int64_t off = 0;

	if (!slot_source_of(st, slot, (uint32_t)d, &vreg, &off)) return 0;
	if (off < 0 || off % 8) return 0;
	int32_t vd = slot->op == IR_LD_PTR ? d : last_def_before(st, vreg, (uint32_t)d);

	if (vd < 0) return 0;
	IRInstr *vin = st->ir->instrs + st->start + (uint32_t)vd;

	if (vin->op != IR_LD_PTR) return 0;
	TypeId vt = type_repr(st->fn->reg_types[vin->dst]);

	if (type_kind(vt) != TK_PTR || types[vt].base != TYPE_VOID) return 0;
	TypeId cls = receiver_class_of(st, in);

	if (cls == TYPE_ERROR || !types[cls].has_vtable) return 0;
	if (vin->imm64 != (int64_t)type_vptr_offset(cls)) return 0;
	if ((uint32_t)(off / 8) > types[cls].vtable_count) return 0;
	int opaque = 0;

	for (TypeId t = 0; t < type_count; t++) {
		if (type_kind(t) != TK_CLASS || !types[t].has_vtable) continue;
		if (class_is_a(t, cls))
			opaque |= vtable_one(st, in, t, (uint32_t)(off / 8), changed);
	}
	if (opaque || !st->reg_n[in->dst]) reg_mark_opaque(st, in->dst, changed);
	return 1;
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

static void fnptr_select_src2 (FnState *st, IRInstr *in, int *changed)
{
	if (in->dst >= st->nn || in->src2 >= st->nn) return;
	reg_add_all(st, in->dst, st->reg_set + in->src2 * INDIRECT_CAP,
			st->reg_n[in->src2], changed);
	if (st->reg_opaque[in->src2] || !st->reg_n[in->src2]
			|| st->slot_opaque[in->src2] || st->slot_stale[in->src2])
		reg_mark_opaque(st, in->dst, changed);
}

static void fnptrs_step (FnState *st, IRInstr *in, uint32_t k, int *changed)
{
	switch (in->op)
	{
	case IR_LD_PTR:
		if (!vtable_step(st, in, k, changed) && in->dst < st->nn && in->dst != NO_REG)
			reg_mark_opaque(st, in->dst, changed);
		return;
	case IR_FN_ADDR:
		if (in->dst < st->nn) reg_add(st, in->dst, in->target, changed);
		return;
	case IR_MOVE: case IR_EXTEND: case IR_CVT:
		fnptrs_copy(st, in, changed, 0);
		return;
	case IR_SELECT:
		fnptrs_copy(st, in, changed, 0);
		fnptr_select_src2(st, in, changed);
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
			fnptrs_step(st, st->ir->instrs + st->start + k, k, &changed);
		if (!changed) {
			st->call_ready = 1;
			return;
		}
	}
}

static int callee_supported (FnState *st, IRFn *cf)
{
	if (cf->ret_count > 1) return 0;
	if (type_is_aggregate(cf->ret_type)) return 0;
	if (cf->decl == NO_NODE || cf->decl >= st->ir->ast->count) return 1;
	ASTNode *n = st->ir->ast->nodes + cf->decl;

	if (n->flags & (NODE_FLAG_DESTROY | NODE_FLAG_INIT)) return 0;
	return 1;
}

static uint32_t *ind_set_of (FnState *st, IRInstr *in)
{
	if (in->op != IR_CALL_IND || !(in->src1 < st->nn)) return NULL;
	if (st->reg_opaque[in->src1] || !st->reg_n[in->src1]) return NULL;
	uint32_t *set = st->reg_set + in->src1 * INDIRECT_CAP;

	for (uint32_t i = 0; i < st->reg_n[in->src1]; i++)
		if (!callee_supported(st, st->ir->fns + set[i])) return NULL;
	return set;
}

static void snapshot_count (FnState *st, uint32_t *entries, uint32_t *pooln)
{
	*entries = 0;
	*pooln = 0;
	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (!ind_set_of(st, in)) continue;
		(*entries)++;
		*pooln += st->reg_n[in->src1];
	}
}

static void scan_snapshot (FnState *st)
{
	uint32_t ec = 0;
	uint32_t pc = 0;

	snapshot_count(st, &ec, &pc);
	if (!ec) return;
	IRCallSnap *entries = arena_alloc(st->root_arena, sizeof(IRCallSnap) * ec);
	uint32_t *pool = arena_alloc(st->root_arena,
			sizeof(uint32_t) * (pc ? pc : 1));
	uint32_t used = 0;
	uint32_t ei = 0;

	for (uint32_t k = 0; k < st->count; k++) {
		IRInstr *in = st->ir->instrs + st->start + k;
		uint32_t *set = ind_set_of(st, in);
		uint32_t n;

		if (!set) continue;
		n = st->reg_n[in->src1];
		entries[ei].k = k;
		entries[ei].off = used;
		entries[ei].n = n;
		for (uint32_t i = 0; i < n; i++) pool[used + i] = set[i];
		used += n;
		ei++;
	}
	st->call_entries = entries;
	st->call_entry_n = ec;
	st->call_pool = pool;
}

static int fnptr_any_set (FnState *st)
{
	for (uint32_t k = 0; k < st->count; k++)
		if (ind_set_of(st, st->ir->instrs + st->start + k)) return 1;
	return 0;
}

static int fnptr_cache_restore (FnState *st)
{
	if (!st->fn->fnptr_done) return 0;
	st->call_entries = st->fn->fnptr_entries;
	st->call_entry_n = st->fn->fnptr_entry_n;
	st->call_pool = st->fn->fnptr_pool;
	st->call_ready = st->fn->fnptr_ready;
	return 1;
}

void scan_fnptrs (FnState *st)
{
	uint32_t n_ind = 0;

	for (uint32_t k = 0; k < st->count; k++)
		if (st->ir->instrs[st->start + k].op == IR_CALL_IND) n_ind++;
	if (!n_ind) return;
	if (fnptr_cache_restore(st)) return;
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
	st->fn->fnptr_done = 1;
	st->fn->fnptr_ready = (uint8_t)st->call_ready;
	st->fn->fnptr_entries = st->call_entries;
	st->fn->fnptr_entry_n = st->call_entry_n;
	st->fn->fnptr_pool = st->call_pool;
}

static int ind_join_set (FnState *st, uint32_t k, uint32_t **set, uint32_t *n)
{
	uint32_t lo = 0;
	uint32_t hi = st->call_entry_n;

	if (!st->call_pool || !hi || k >= st->count) return 0;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;

		if (st->call_entries[mid].k < k) lo = mid + 1;
		else hi = mid;
	}
	if (lo >= st->call_entry_n || st->call_entries[lo].k != k
			|| !st->call_entries[lo].n) return 0;
	*set = st->call_pool + st->call_entries[lo].off;
	*n = st->call_entries[lo].n;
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

static void join_ret_delete (FnState *st, IRInstr *in, IRFn *cf0, int may_null, uint32_t k)
{
	RetSpec rs = { .root = in->dst, .k = k,
			.sym = class_sym_of(st->d, st->fn->reg_types[in->dst]),
			.release = cf0->ret_release, .init = 1,
			.may_null = (uint8_t)may_null };

	ret_heap(st, &rs);
}

static int join_ret_scan (FnState *st, uint32_t *set, uint32_t n, uint8_t eff)
{
	int flags = 3;

	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];

		if (cf->ret_effect != eff) flags &= ~1;
		if (cf->ret_effect == IR_RET_NONE) flags &= ~2;
	}
	return flags;
}

static int join_ret_release_same (FnState *st, IRFn *cf0, uint32_t *set, uint32_t n)
{
	for (uint32_t i = 1; i < n; i++)
		if (!release_same(cf0->ret_release, st->ir->fns[set[i]].ret_release))
			return 0;
	return 1;
}

static uint8_t join_cell_uniform (FnState *st, uint32_t *set, uint32_t n, uint32_t slot)
{
	uint8_t v = 0;

	for (uint32_t i = 0; i < n; i++) {
		IRFn *cf = st->ir->fns + set[i];
		uint8_t c = cf->param_cell && slot < cf->param_count
				? cf->param_cell[slot] : 0;

		if (!i) v = c;
		else if (c != v) return 255;
	}
	return v;
}

static int32_t pointee_value_ident (FnState *st, uint32_t reg)
{
	Repr *r = st->regs + reg;
	int64_t off = 0;

	if (r->alias >= 0) {
		int32_t at = find_cell(st, (uint32_t)r->alias, r->alias_off, 0);

		if (at >= 0) return (int32_t)st->cells[at].ident;
		if ((uint32_t)r->alias < st->nn && st->regs[r->alias].prov >= 0)
			return st->regs[r->alias].prov;
		return -1;
	}
	int32_t root = pointee_root(st, reg, &off);

	if (root < 0) return -1;
	int32_t at = find_cell(st, (uint32_t)root, off, 1);
	return at >= 0 ? (int32_t)st->cells[at].ident : -1;
}

static void join_ret (FnState *st, IRInstr *in, uint32_t *set, uint32_t n, uint32_t k)
{
	IRFn *cf0 = st->ir->fns + set[0];
	uint8_t eff = cf0->ret_effect;

	if (in->dst >= st->nn) return;
	int scan = join_ret_scan(st, set, n, eff);
	int uniform = scan & 1, any = scan & 2;
	int may_null = join_any_may_null(st, set, n);
	if (uniform && eff == IR_RET_NONE) return;
	if (uniform && eff == IR_RET_DELETE) {
		join_ret_delete(st, in, cf0, may_null, k);
		return;
	}
	if (uniform && eff == IR_RET_DROP) {
		TypeId rt = fn_ret_node(st->ir, cf0) != NO_NODE
				? fn_ret_type_at(st->ir, cf0, 0) : st->fn->reg_types[in->dst];
		int32_t sym = (int32_t)class_sym_of(st->d, rt);

		st->regs[in->dst].class_ret = sym;
		st->sum.last_ret_class = sym;
		return;
	}
	if (uniform && eff == IR_RET_RELEASE
			&& join_ret_release_same(st, cf0, set, n)) {
		RetSpec rs = { .root = in->dst, .k = k, .sym = NO_SYMBOL,
				.release = cf0->ret_release, .may_null = (uint8_t)may_null };

		ret_heap(st, &rs);
		return;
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
	if (!(val < st->nn)) return;
	Repr *r = st->regs + val;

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
	int32_t vararg_start;
	int sret;
	uint8_t dyn_destroy;
	uint8_t reset_init;
} CallCtx;

static uint32_t param_slot_next (ASTNode *pn)
{
	uint32_t eight = struct_eightbytes(pn->data_type);

	return eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
}

static int32_t typed_vararg_start (IR *ir, IRFn *fn)
{
	uint32_t slot = 0;
	uint32_t start = 0;

	if (!fn || fn->decl == NO_NODE || fn->decl >= ir->ast->count) return -1;
	ASTNode *args = ir->ast->nodes + ir->ast->nodes[fn->decl].child;

	if (!(args->flags & NODE_FLAG_VARARG_TYPED)) return -1;
	for (uint32_t p = args->child; p != NO_NODE;
			p = ir->ast->nodes[p].next_bro) {
		start = slot;
		slot += param_slot_next(ir->ast->nodes + p);
	}
	return (int32_t)start;
}

static int slice_param_at (IR *ir, IRFn *fn, uint32_t slot)
{
	uint32_t cur = 0;

	if (!fn || fn->decl == NO_NODE || fn->decl >= ir->ast->count) return 0;
	ASTNode *args = ir->ast->nodes + ir->ast->nodes[fn->decl].child;
	for (uint32_t p = args->child; p != NO_NODE;
			p = ir->ast->nodes[p].next_bro) {
		ASTNode *pn = ir->ast->nodes + p;

		if (cur == slot && type_dyn_rank(pn->data_type) > 0) return 1;
		cur += param_slot_next(pn);
	}
	return 0;
}

#define ELEM_RELEASED 1
#define ELEM_DROPPED 4
#define ELEM_ESCAPE 5

static int elem_roots (FnState *st, uint32_t reg, uint32_t *roots)
{
	Repr *r = st->regs + reg;
	int nroot = 0;

	roots[nroot++] = reg;
	if (r->alias >= 0 && (uint32_t)r->alias < st->nn)
		roots[nroot++] = (uint32_t)r->alias;
	if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn)
		roots[nroot++] = (uint32_t)r->load_root;
	if (r->origin >= 0 && (uint32_t)r->origin < st->nn)
		roots[nroot++] = (uint32_t)r->origin;
	return nroot;
}

static uint32_t elem_collect_root (FnState *st, uint32_t root, uint32_t *ids, uint32_t nid)
{
	for (uint32_t c = 0; c < st->ncell; c++) {
		Cell *cell = st->cells + c;

		if (!cell->dead && cell->root == root
				&& (cell->space == 2 || cell->space == 0)
				&& nid < CELL_CAP)
			ids[nid++] = cell->ident;
	}
	return nid;
}

static uint32_t elem_collect (FnState *st, uint32_t *roots, int nroot, uint32_t *ids)
{
	uint32_t nid = 0;

	for (int i = 0; i < nroot; i++) {
		int dup = 0;

		for (int j = 0; j < i; j++) dup |= roots[j] == roots[i];
		if (!dup) nid = elem_collect_root(st, roots[i], ids, nid);
	}
	return nid;
}

static int elem_apply (FnState *st, uint32_t reg, int what, uint32_t k)
{
	if (reg >= st->nn) return 0;
	Repr *r = st->regs + reg;
	uint32_t roots[4];
	uint32_t ids[CELL_CAP];
	int found = 0;

	int nroot = elem_roots(st, reg, roots);
	uint32_t nid = elem_collect(st, roots, nroot, ids);
	for (uint32_t i = 0; i < nid; i++) {
		Ident *p = st->d->idents + ids[i];

		if (what == ELEM_RELEASED) {
			p->released = 1;
			destroy_mark_dead(st, (int32_t)ids[i]);
		} else if (what == ELEM_DROPPED) {
			p->dropped = 1;
			destroy_mark_dead(st, (int32_t)ids[i]);
		} else escape_ident(st->d, (int32_t)ids[i], ESC_WHY_NONE);
		touch_ident(st, (int32_t)ids[i], k);
		found = 1;
	}
	if (found && what == ELEM_ESCAPE) escape_repr(st, r, st->root_init);
	return found;
}

static int elem_what_for (CallCtx *cx, Pending *p, uint8_t eff, uint8_t cell)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;

	if (fn && !cx->joined && (int32_t)p->slot == cx->vararg_start
			&& fn->has_vararg_effect) {
		if (fn->vararg_effect == IR_EFFECT_RELEASED) return ELEM_RELEASED;
		if (fn->vararg_effect == IR_EFFECT_ESCAPE) return ELEM_ESCAPE;
		return 0;
	}
	if (cx->joined) {
		IRFn *cf0 = st->ir->fns + cx->jset[0];
		uint8_t jc;

		if (!slice_param_at(st->ir, cf0, p->slot)) return 0;
		jc = join_cell_uniform(st, cx->jset, cx->jn, p->slot);
		if (jc == 1 || jc == 2) return ELEM_RELEASED;
		if (jc == 4) return ELEM_DROPPED;
		if (jc == 255) return ELEM_ESCAPE;
		return 0;
	}
	if (!fn || !slice_param_at(st->ir, fn, p->slot)) return 0;
	if (cell == 1) return ELEM_RELEASED;
	if (cell == 4) return ELEM_DROPPED;
	if (eff == IR_EFFECT_RELEASED) return ELEM_RELEASED;
	if (eff == IR_EFFECT_DROPPED) return ELEM_DROPPED;
	if (eff == IR_EFFECT_ESCAPE || eff == IR_EFFECT_MAYBE_RELEASED)
		return ELEM_ESCAPE;
	return 0;
}

static uint8_t arg_cell_kind (CallCtx *cx, IRFn *fn, Pending *p)
{
	uint8_t cell = fn && fn->param_cell && p->slot < fn->param_count
			? fn->param_cell[p->slot] : 0;

	if (cx->joined && !fn) {
		uint8_t jc = join_cell_uniform(cx->st, cx->jset, cx->jn, p->slot);

		if (jc != 255) cell = jc;
	}
	return cell;
}

static void arg_apply_cell (CallCtx *cx, Pending *p, uint8_t cell)
{
	FnState *st = cx->st;

	if (cell == 1 || (cell == 2 && cx->joined)) {
		param_consume(st, p->val, cx->fn, cx->k);
		return;
	}
	if (cell == 2) {
		param_own(st, cx->fn, p->val, p->slot, cx->k);
		return;
	}
	if (cell == 4) {
		int32_t pid = pointee_value_ident(st, p->val);
		if (pid >= 0) {
			st->d->idents[pid].dropped = 1;
			record_rel_site(st, pid, cx->k);
			destroy_mark_dead(st, pid);
		}
		return;
	}
	if (cx->joined && join_cell_uniform(st, cx->jset, cx->jn, p->slot) == 255) {
		int32_t pid = pointee_value_ident(st, p->val);
		if (pid >= 0) escape_ident(st->d, pid, ESC_WHY_INDIRECT);
	}
}

static int arg_was_dropped (FnState *st, uint32_t reg)
{
	Repr *r;
	int32_t id;

	if (!(reg < st->nn)) return 0;
	r = st->regs + reg;
	id = r->prov >= 0 ? r->prov : r->derived;
	if (id < 0 && r->alias >= 0 && (uint32_t)r->alias < st->nn)
		id = st->root_init[r->alias];
	return id >= 0 && st->d->idents[id].dropped;
}

static uint8_t call_arg_eff (CallCtx *cx, Pending *p)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;

	if (cx->dyn_destroy && p->slot == 0) return IR_EFFECT_DROPPED;
	if (fn && p->slot == 0 && arg_was_dropped(st, p->val)
			&& fn->decl != NO_NODE && fn->decl < st->ir->ast->count
			&& (st->ir->ast->nodes[fn->decl].flags & NODE_FLAG_INIT))
		return IR_EFFECT_REINIT;
	if (fn && fn->has_effects && fn->param_effects && p->slot < fn->effect_count)
		return fn->param_effects[p->slot];
	if (fn && fn->has_vararg_effect && p->slot >= fn->param_count)
		return fn->vararg_effect;
	if (cx->joined) return join_eff(st, cx->jset, cx->jn, p->slot);
	return IR_EFFECT_ESCAPE;
}

static void class_arg_touch (FnState *st, uint32_t reg, uint32_t k)
{
	if (reg >= st->nn) return;
	Repr *r = st->regs + reg;
	int32_t root = r->load_root;

	if (root < 0 && r->alias >= 0 && (uint32_t)r->alias < st->nn) root = r->alias;
	if (root < 0) return;
	if ((uint32_t)root >= st->nn) return;
	touch_root(st, (uint32_t)root, k);
	int64_t off = r->load_root >= 0 ? r->load_off : r->alias_off;
	int32_t at = find_cell(st, (uint32_t)root, off, 0);

	if (at >= 0) touch_ident(st, (int32_t)st->cells[at].ident, k);
}

static void class_arg_escape (FnState *st, uint32_t reg)
{
	int32_t id = class_value_ident(st, reg);

	if (id >= 0) escape_ident(st->d, id, ESC_WHY_NONE);
	if (reg >= st->nn) return;
	Repr *r = st->regs + reg;
	int32_t root = r->load_root;

	if (root < 0 && r->alias >= 0 && (uint32_t)r->alias < st->nn) root = r->alias;
	if (root >= 0 && (uint32_t)root < st->nn) escape_root(st, (uint32_t)root);
}

static inline int call_arg_class (FnState *st, IRFn *fn, uint32_t slot)
{
	TypeId cpt = TYPE_ERROR;
	uint32_t cn8 = 0;

	return fn && fn_class_param_slot(st->ir, fn, slot, &cpt, &cn8) && cn8;
}

static void call_apply_arg (CallCtx *cx, Pending *p, uint32_t i)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;

	touch_reg(st, p->val, cx->k);
	touch_cell_addr(st, p->val, cx->k);
	if (p->val < st->nn && st->regs[p->val].alias >= 0
			&& (uint32_t)st->regs[p->val].alias < st->nn)
		st->regs[st->regs[p->val].alias].fn_of = -1;
	if (i == 0) cx->first_arg = p->val;
	if (cx->reset_init && p->slot == 0) return;
	int is_class = call_arg_class(st, fn, p->slot);

	if (is_class) class_arg_touch(st, p->val, cx->k);
	uint8_t eff = call_arg_eff(cx, p);
	uint8_t cell = arg_cell_kind(cx, fn, p);

	if (is_class && eff == IR_EFFECT_ESCAPE)
		class_arg_escape(st, p->val);
	if (fn && fn->ret_alias_valid && p->slot == fn->ret_alias_arg) {
		cx->alias_val = (int32_t)p->val;
		return;
	}
	int ewhat = elem_what_for(cx, p, eff, cell);
	if (ewhat && elem_apply(st, p->val, ewhat, cx->k)) {
		if (cx->sret && p->slot == 0) cx->sret_reg = p->val;
		return;
	}
	EffectSpec es = { .reg = p->val, .eff = eff,
			.sym = fn ? fn->destroy_sym : NO_SYMBOL, .k = cx->k,
			.callee = fn, .cells = !cell };
	apply_effect(st, &es);
	if (cx->joined && eff == IR_EFFECT_ESCAPE) ind_mark_arg(st, p->val);
	arg_apply_cell(cx, p, cell);
	if (cx->sret && p->slot == 0) cx->sret_reg = p->val;
}

static void call_apply_args (CallCtx *cx)
{
	FnState *st = cx->st;

	for (uint32_t i = 0; i < st->arg_n; i++)
		call_apply_arg(cx, st->args + i, i);
}

static int fn_is_class_destroy (FnState *st, IRFn *fn)
{
	if (!fn || fn->decl == NO_NODE || fn->decl >= st->ir->ast->count) return 0;
	return (st->ir->ast->nodes[fn->decl].flags & NODE_FLAG_DESTROY) != 0;
}

static int32_t destroy_target_ident (FnState *st, uint32_t reg)
{
	int32_t id = value_ident(st, reg);

	if (id >= 0) return id;
	if (!(reg < st->nn)) return -1;
	Repr *r = st->regs + reg;

	if (r->alias >= 0 && r->alias_off == 0
			&& (uint32_t)r->alias < st->nn
			&& st->root_init[r->alias] >= 0)
		return st->root_init[r->alias];
	return -1;
}

static void retarget_destroy_call (FnState *st, IRFn *fn, IRInstr *in)
{
	if (!fn_is_class_destroy(st, fn)) return;
	for (uint32_t i = 0; i < st->arg_n; i++) {
		uint32_t reg = st->args[i].val;
		int32_t id;

		if (st->args[i].slot != 0) continue;
		id = destroy_target_ident(st, reg);
		if (id < 0) return;
		Ident *p = st->d->idents + id;

		if (!p->concrete && p->kind != IDENT_STACK) return;
		uint32_t sym = p->destroy_sym;

		if (sym == NO_SYMBOL || sym >= st->ir->symtab->count) return;
		uint32_t dst = st->ir->symtab->symbols[sym].ir_id;

		if (dst < st->ir->fn_count && dst != in->target) in->target = dst;
		return;
	}
}

static void nop_destroy_call (CallCtx *cx)
{
	FnState *st = cx->st;
	IRInstr *in = cx->in;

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

static uint32_t fn_reg_root (FnState *st, uint32_t reg)
{
	for (uint32_t hop = 0; hop < 8 && (reg < st->nn); hop++) {
		Repr *r = st->regs + reg;

		if (r->alias >= 0) return (uint32_t)r->alias;
		if (r->origin >= 0 && (uint32_t)r->origin != reg) {
			reg = (uint32_t)r->origin;
			continue;
		}
		return reg;
	}
	return reg;
}

static uint32_t ir_def_index (IR *ir, IRFn *fn, uint32_t before, uint32_t reg)
{
	for (uint32_t i = before; i > 0; i--) {
		uint32_t at = fn->start + i - 1;

		if (ir->instrs[at].dst == reg) return i - 1;
	}
	return NO_REG;
}

static int ir_reg_returns_root (IR *ir, IRFn *fn, uint32_t before, uint32_t reg, uint32_t root)
{
	for (uint32_t hop = 0; hop < 12; hop++) {
		if (reg == root) return 1;
		uint32_t di = ir_def_index(ir, fn, before, reg);

		if (di == NO_REG) {
			uint32_t at = fn->start + before;

			if (at < ir->instr_count && ir->instrs[at].op == IR_RET
					&& ir->instrs[at].src1 == reg) {
				for (uint32_t j = 0; j < before; j++)
					if (ir->instrs[fn->start + j].dst == root
							&& ir->instrs[fn->start + j].op
								== IR_PARAM) return root == reg;
			}
			return 0;
		}
		IRInstr *in = ir->instrs + fn->start + di;

		if (in->op == IR_MOVE || in->op == IR_EXTEND || in->op == IR_CVT) {
			reg = in->src1;
			before = di;
			continue;
		}
		if (in->op == IR_ADDR_LOCAL)
			return in->src1 == root;
		if (in->op == IR_LD_PTR || in->op == IR_LD_LOCAL) {
			reg = in->src1;
			before = di;
			continue;
		}
		return 0;
	}
	return 0;
}

static int fn_returns_root (IR *ir, IRFn *fn, uint32_t root)
{
	for (uint32_t i = 0; i < fn->count; i++) {
		IRInstr *in = ir->instrs + fn->start + i;

		if (in->op != IR_RET || in->src1 == NO_REG) continue;
		if (ir_reg_returns_root(ir, fn, i, in->src1, root)) return 1;
	}
	return 0;
}

static int fn_is_release_call (FnState *st, IRFn *fn)
{
	if (!fn) return 0;
	if (fn_is_class_destroy(st, fn)) return 1;
	if (!fn->sym) return 0;
	if (strcmp(fn->sym, "free") == 0) return 1;
	if (st->ir->dealloc_fn != NO_REG
			&& fn == st->ir->fns + st->ir->dealloc_fn) return 1;
	return 0;
}

static uint32_t pending_arg0 (FnState *st, uint32_t slot)
{
	for (uint32_t i = 0; i < st->arg_n; i++)
		if (st->args[i].slot == slot) return st->args[i].val;
	return NO_REG;
}

static int32_t reset_arg_ident (FnState *st, uint32_t reg)
{
	if (reg >= st->nn) return -1;
	Repr *r = st->regs + reg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (id >= 0) return id;
	if (r->alias >= 0 && (uint32_t)r->alias < st->nn) {
		id = st->root_init[r->alias];
		if (id >= 0) return id;
		int32_t at = find_cell(st, (uint32_t)r->alias, r->alias_off, 0);

		if (at >= 0) return (int32_t)st->cells[at].ident;
	}
	return -1;
}

static void reset_rebind_ident (FnState *st, int32_t old, int32_t nid)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->prov == old) { rp->prov = nid; rp->dead = 0; rp->may_dead = 0; }
		if (rp->derived == old) { rp->derived = nid; rp->dead = 0; rp->may_dead = 0; }
		if (st->root_init[r] == old) st->root_init[r] = nid;
		if (st->root_ids[r] == old) st->root_ids[r] = nid;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((int32_t)st->cells[i].ident == old) {
			st->cells[i].ident = (uint32_t)nid;
			st->cells[i].dead = 0;
		}
}

static void reset_prepare_init (FnState *st, CallCtx *cx, uint32_t arg)
{
	if (arg == NO_REG || arg >= st->nn) return;
	int32_t old = reset_arg_ident(st, arg);

	if (old < 0 || (uint32_t)old >= st->d->ident_count) return;
	Ident *oldp = st->d->idents + old;

	if (oldp->kind != IDENT_HEAP) return;
	int32_t nid = cx->k < st->count ? st->root_site[cx->k] : -1;

	if (nid < 0) {
		nid = new_ident(st, oldp->kind, cx->k, oldp->root);
		if (nid >= 0 && cx->k < st->count) st->root_site[cx->k] = nid;
	}
	if (nid < 0) return;
	Ident *np = st->d->idents + nid;
	uint32_t dsym = cx->fn ? cx->fn->destroy_sym : oldp->destroy_sym;

	np->owned = oldp->owned;
	np->release_sym = oldp->release_sym;
	np->may_null = oldp->may_null;
	np->pointee_owned = oldp->pointee_owned;
	np->inited = 1;
	np->destroy_sym = dsym;
	np->concrete = 1;
	reset_rebind_ident(st, old, nid);
	oldp->dropped = 1;
	oldp->unproven = 0;
	cx->reset_init = 1;
}

static int defer_clone_suppress (FnState *st, CallCtx *cx)
{
	IR *ir = st->ir;
	IRFn *fn = cx->fn;
	uint32_t k = cx->k;

	if (ir->origins[st->start + k] != IR_ORIGIN_DEFER_CLONE) return 0;
	if (!fn_is_release_call(st, fn)) return 0;
	uint32_t arg = pending_arg0(st, 0);

	if (arg == NO_REG || arg >= st->nn) return 0;
	uint32_t root = fn_reg_root(st, arg);

	return fn_returns_root(ir, st->fn, root);
}

static void call_destroy_nop (CallCtx *cx)
{
	FnState *st = cx->st;
	IRFn *fn = cx->fn;

	if (cx->dyn_destroy) {
		if (cx->first_arg == NO_REG || cx->first_arg >= st->nn) return;
		Repr *r = st->regs + cx->first_arg;
		int32_t id = r->prov >= 0 ? r->prov : r->derived;

		if (id >= 0 && st->d->idents[id].kind == IDENT_HEAP
				&& !st->d->idents[id].inited)
			nop_destroy_call(cx);
		return;
	}
	if (!(fn && fn->decl != NO_NODE && fn->decl < st->ir->ast->count
			&& (st->ir->ast->nodes[fn->decl].flags & NODE_FLAG_DESTROY)
			&& cx->first_arg != NO_REG && cx->first_arg < st->nn))
		return;
	Repr *r = st->regs + cx->first_arg;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (!(id >= 0 && st->d->idents[id].kind == IDENT_HEAP
			&& !st->d->idents[id].inited))
		return;
	nop_destroy_call(cx);
}

static int is_syn_release (FnState *st, const char *rel)
{
	IR *ir = st->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++)
		if (ir->fns[f].is_syn && ir->fns[f].sym && !strcmp(ir->fns[f].sym, rel))
			return 1;
	return 0;
}

static void ret_attach_pre_release (FnState *st, int32_t id, IRFn *fn, uint32_t slot, const char *rel)
{
	if (id < 0) return;
	Ident *p = st->d->idents + id;

	if (p->escaped || p->released || p->dropped || p->borrowed) return;
	TypeId t = type_repr(fn_ret_type_at(st->ir, fn, slot));
	TypeKind k = type_kind(t);
	if (k != TK_PTR && k != TK_SLICE) return;
	record_pre_release(st, id, rel);
}

static int32_t add_capture_row (FnState *st, uint32_t point, int32_t pre_idx, uint32_t arm_global)
{
	Destroyer *d = st->d;

	if (d->insert_count >= d->insert_cap) return -1;
	Insertion row = {0};

	row.fn = st->fidx;
	row.point = point;
	row.reg = NO_REG;
	row.defer = NO_DEFER;
	row.snap_destroy = NO_SYMBOL;
	row.dyn_reg = NO_REG;
	row.dyn_type = TYPE_VOID;
	row.capture = 1;
	row.pre_idx = (uint32_t)pre_idx;
	row.arm_global = arm_global;
	d->inserts[d->insert_count++] = row;
	return (int32_t)(d->insert_count - 1);
}

static uint32_t call_capture_point (FnState *st, uint32_t k)
{
	if (k + 1 < st->count
			&& st->ir->instrs[st->start + k + 1].op == IR_RETHI)
		return k + 1;
	return k;
}

static int32_t build_slot_pre_chain (FnState *st, IRFn *fn, uint32_t slot, uint32_t k, TypeId ret_type)
{
	int32_t head = -1;
	int32_t tail = -1;
	uint32_t cap_point = call_capture_point(st, k);

	for (uint32_t i = 0; i < fn->pre_defer_count; i++) {
		IRPreDefer *sp = fn->pre_defers + i;

		if (sp->slot != slot) continue;
		int32_t idx = new_pre_defer_entry(st->d, sp->sym, sp->arm_global, sp->releases, ret_type);

		if (idx < 0) continue;
		PreRelease *pr = st->d->pre_releases + idx;

		if (head < 0) head = idx;
		else st->d->pre_releases[tail].next = idx;
		tail = idx;
		pr->next = -1;
		if (sp->arm_global != NO_REG)
			add_capture_row(st, cap_point, idx, sp->arm_global);
	}
	return head;
}

static void attach_pre_chain (Destroyer *d, Ident *p, int32_t head)
{
	if (head < 0) return;
	int32_t tail = head;

	while (d->pre_releases[tail].next >= 0) tail = d->pre_releases[tail].next;
	d->pre_releases[tail].next = p->pre_release;
	p->pre_release = head;
}

static int32_t sret_slot_ident (FnState *st, CallCtx *cx, IRFn *fn, uint32_t slot)
{
	if (!(cx->sret_reg < st->nn)) return -1;
	Repr *sr = st->regs + cx->sret_reg;

	if (sr->alias < 0 || sr->alias_off != 0) return -1;
	uint32_t ret = fn_ret_node(st->ir, fn);

	if (ret == NO_NODE) return -1;
	int64_t off = ret_off(st->ir, ret, slot);
	int32_t at = find_cell(st, (uint32_t)sr->alias, off, 0);

	if (at >= 0) return (int32_t)st->cells[at].ident;
	return off == 0 ? st->root_init[sr->alias] : -1;
}

static void ret_attach_new_pre (FnState *st, CallCtx *cx, IRFn *fn, uint32_t k)
{
	IR *ir = st->ir;
	uint32_t ret = fn_ret_node(ir, fn);

	if (ret == NO_NODE || !fn->pre_defer_count || st->summary) return;
	uint32_t n = fn_ret_count(ir, fn);

	for (uint32_t i = 0; i < n; i++) {
		TypeId t = fn_ret_type_at(ir, fn, i);
		int32_t chain = build_slot_pre_chain(st, fn, i, k, t);

		if (chain < 0) continue;
		if (type_kind(type_repr(t)) == TK_CLASS && !fn_uses_sret(ir, ret)) {
			if (cx->in->dst < st->nn) st->regs[cx->in->dst].pre_head = chain;
			st->sum.last_pre_head = chain;
			continue;
		}
		int32_t id = -1;

		if (fn_uses_sret(ir, ret)) id = sret_slot_ident(st, cx, fn, i);
		else if (cx->in->dst < st->nn) {
			Repr *r = st->regs + cx->in->dst;

			id = r->prov >= 0 ? r->prov : r->derived;
		}
		if (id >= 0) attach_pre_chain(st->d, st->d->idents + id, chain);
	}
}

static void ret_apply_pre_release (FnState *st, uint32_t dst, IRFn *fn, uint32_t slot)
{
	const char *rel = fn_ret_pre_release(fn, slot);

	if (st->summary || !rel || !is_syn_release(st, rel)) return;
	if (!(dst < st->nn)) return;
	Repr *r = st->regs + dst;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	ret_attach_pre_release(st, id, fn, slot, rel);
}

static void ret_apply_sret_pre_release (FnState *st, CallCtx *cx, IRFn *fn, uint32_t slot)
{
	const char *rel = fn_ret_pre_release(fn, slot);

	if (st->summary || !rel || !is_syn_release(st, rel)) return;
	if (!(cx->sret_reg < st->nn)) return;
	Repr *sr = st->regs + cx->sret_reg;

	if (sr->alias < 0 || sr->alias_off != 0) return;
	uint32_t ret = fn_ret_node(st->ir, fn);

	if (ret == NO_NODE) return;
	int64_t off = ret_off(st->ir, ret, slot);
	int32_t at = find_cell(st, (uint32_t)sr->alias, off, 0);

	if (at < 0) return;
	ret_attach_pre_release(st, (int32_t)st->cells[at].ident, fn, slot, rel);
}

static void link_sret_alias (FnState *st, CallCtx *cx)
{
	uint32_t sreg = cx->sret_reg;
	uint32_t arg = (uint32_t)cx->alias_val;

	if (!(sreg < st->nn) || !(arg < st->nn)) return;
	Repr *sr = st->regs + sreg;

	if (sr->alias < 0 || (uint32_t)sr->alias >= st->nn) return;
	Repr *ar = st->regs + arg;
	int32_t id = ar->prov;

	if (id < 0 && ar->load_root >= 0) {
		int32_t at = find_cell(st, (uint32_t)ar->load_root, ar->load_off, 0);

		if (at >= 0) id = (int32_t)st->cells[at].ident;
	}
	if (id < 0 || (uint32_t)id >= st->d->ident_count) return;
	CellRef c = { .root = (uint32_t)sr->alias, .off = 0, .id = id, .k = cx->k };

	put_cell(st, &c);
}

static void call_finish_ret (CallCtx *cx, int ind)
{
	FnState *st = cx->st;
	IRInstr *in = cx->in;
	IRFn *fn = cx->fn;
	uint32_t k = cx->k;

	st->sum.last_pre_head = -1;
	kill_reg(st, in->dst, k);
	if (in->dst < st->nn) st->regs[in->dst].from_call = 1;
	if (cx->alias_val >= 0 && in->dst < st->nn && (uint32_t)cx->alias_val < st->nn) {
		st->regs[in->dst] = st->regs[cx->alias_val];
		st->regs[in->dst].from_call = 1;
		st->use_k[in->dst] = k;
		if (fn) ret_apply_pre_release(st, in->dst, fn, 0);
		return;
	}
	if (cx->alias_val >= 0 && cx->sret_reg < st->nn) link_sret_alias(st, cx);
	if (cx->joined) {
		join_ret(st, in, cx->jset, cx->jn, k);
		return;
	}
	if (ind || !fn || (!fn->has_effects && fn->count)) return;
	apply_ret(st, fn, in, k, cx->sret_reg);
	if (st->record) ret_attach_new_pre(st, cx, fn, k);
	if (fn->ret_pre_releases) {
		uint32_t n = fn->ret_count > 1 ? fn->ret_count : 1;

		for (uint32_t i = 0; i < n; i++) {
			if (in->dst < st->nn)
				ret_apply_pre_release(st, in->dst, fn, i);
			else ret_apply_sret_pre_release(st, cx, fn, i);
		}
	}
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
		if (c->id >= 0) {
			field_link(st, (int32_t)c->id, c->root, c->off, c->space, fn->field_rec_type[i]);
			record_transfer(st, c->root, c->off, (int32_t)c->id);
		}
		return;
	}
	int32_t id = new_ident(st, IDENT_HEAP, c->k, c->root);

	if (id < 0) return;
	Ident *p = st->d->idents + id;

	p->owned = 1;
	p->inited = fn->field_rec_destroy[i] != NO_SYMBOL;
	p->release_sym = fn->field_rec_release[i];
	p->destroy_sym = fn->field_rec_destroy[i];
	p->cell_type = fn->field_rec_type[i];
	c->id = id;
	put_cell(st, c);
	touch_ident(st, id, c->k);
	field_link(st, id, c->root, c->off, c->space, fn->field_rec_type[i]);
	record_transfer(st, c->root, c->off, id);
}

static void apply_global_transfer (FnState *st, IRFn *fn, uint32_t i,
		uint32_t reg, uint32_t k)
{
	uint32_t gid = st->regs[reg].gref;
	CellRef c = { .root = reg, .off = fn->field_rec_off[i], .k = k };

	apply_transfer_install(st, fn, i, &c);
	int32_t at = find_cell(st, c.root, c.off, 0);

	if (at >= 0 && (uint32_t)gid < st->d->ident_count) {
		c.id = st->cells[at].ident;
		Ident *p = st->d->idents + c.id;

		p->in_container = 1;
		p->returned = 1;
		record_global_elem(st, gid, &c);
	}
}

static void apply_one_transfer (FnState *st, IRFn *fn, uint32_t i, uint32_t k)
{
	uint32_t reg = NO_REG;

	for (uint32_t a = 0; a < st->arg_n; a++)
		if (st->args[a].slot == fn->field_rec_slot[i]) reg = st->args[a].val;
	if (!(reg < st->nn)) return;
	uint8_t space = 0;
	int64_t off;
	uint32_t root;

	if (st->regs[reg].addr_global && st->regs[reg].gref >= 0
			&& reg_agg_addr(st, reg)) {
		apply_global_transfer(st, fn, i, reg, k);
		return;
	}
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
static void mark_field_released (FnState *st, int32_t root, int64_t off, uint32_t k)
{
	int32_t at = find_cell(st, (uint32_t)root, off, 0);

	if (at < 0) at = find_cell(st, (uint32_t)root, off, 1);
	if (at < 0) at = find_cell(st, (uint32_t)root, off, 2);
	if (at < 0) return;
	int32_t id = (int32_t)st->cells[at].ident;
	st->d->idents[id].released = 1;
	record_rel_site(st, id, k);
	destroy_mark_dead(st, id);
}

static void apply_release_records (FnState *st, IRFn *fn, uint32_t k)
{
	if (!fn->field_rec_count) return;
	for (uint32_t i = 0; i < fn->field_rec_count; i++) {
		uint32_t reg = NO_REG;

		if (fn->field_rec_kind[i] != FREC_RELEASE) continue;
		for (uint32_t a = 0; a < st->arg_n; a++)
			if (st->args[a].slot == fn->field_rec_slot[i]) reg = st->args[a].val;
		if (!(reg < st->nn)) continue;
		int64_t off = 0;
		int32_t root = release_root_of(st, reg, k, &off);

		if (!off) off = fn->field_rec_off[i];

		if (root < 0 || (uint32_t)root >= st->nn) continue;
		if (!st->summary) {
			mark_field_released(st, root, off, k);
			continue;
		}
		int32_t slot = release_param_slot(st, (uint32_t)root, off);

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

static void track_assign_init (FnState *st, IRFn *fn, CallCtx *cx, uint32_t k)
{
	if (!fn || fn->len < 9 || cx->first_arg >= st->nn) return;
	if (memcmp(fn->name + fn->len - 9, "op$assign", 9) != 0) return;
	Repr *ar = st->regs + cx->first_arg;

	if (ar->alias < 0 || ar->alias_off != 0) return;
	if (st->root_init[ar->alias] >= 0) return;
	root_stack_ident(st, (uint32_t)ar->alias, class_sym_of(st->d, st->fn->reg_types[ar->alias]), k);
}

static IRFn *call_resolve_fn (FnState *st, IRInstr *in, int *ind)
{
	IRFn *fn = *ind ? NULL : st->ir->fns + in->target;

	if (*ind && in->src1 < st->nn && st->regs[in->src1].fn_of >= 0
			&& (uint32_t)st->regs[in->src1].fn_of < st->ir->fn_count) {
		fn = st->ir->fns + st->regs[in->src1].fn_of;
		*ind = 0;
	}
	return fn;
}

static int call_skip_defer_clone (FnState *st, CallCtx *cx)
{
	if (!defer_clone_suppress(st, cx)) return 0;
	st->in_args = 1;
	for (uint32_t i = 0; i < st->arg_n; i++)
		touch_reg(st, st->args[i].val, cx->k);
	st->in_args = 0;
	nop_destroy_call(cx);
	st->arg_n = 0;
	return 1;
}

static int call_skip_dropped_destroy (FnState *st, CallCtx *cx)
{
	if (!st->record || !fn_is_class_destroy(st, cx->fn)) return 0;
	if (st->ir->origins[st->start + cx->k] == IR_ORIGIN_BASE_DESTROY) return 0;
	uint32_t arg = pending_arg0(st, 0);

	if (arg == NO_REG || !arg_was_dropped(st, arg)) return 0;
	nop_destroy_call(cx);
	st->arg_n = 0;
	return 1;
}

static void call_tail (FnState *st, CallCtx *cx, int ind)
{
	st->in_args = 0;
	st->arg_n = 0;
	call_destroy_nop(cx);
	call_finish_ret(cx, ind);
}

static void mark_indirect_args (FnState *st, CallCtx *cx, int ind)
{
	if (!ind || cx->joined || cx->dyn_destroy) return;
	for (uint32_t i = 0; i < st->arg_n; i++)
		ind_mark_arg(st, st->args[i].val);
}

void apply_call (FnState *st, IRInstr *in, uint32_t k)
{
	dyn_invalidate_call(st);
	int ind = in->op == IR_CALL_IND;
	IRFn *fn = call_resolve_fn(st, in, &ind);
	CallCtx cx = { .st = st, .in = in, .k = k, .fn = fn,
			.alias_val = -1, .sret_reg = NO_REG, .first_arg = NO_REG,
			.n_args = st->arg_n };

	cx.vararg_start = typed_vararg_start(st->ir, fn);
	cx.joined = ind && ind_join_set(st, k, &cx.jset, &cx.jn);
	uint32_t rnode = fn ? fn_ret_node(st->ir, fn) : NO_NODE;

	cx.sret = rnode != NO_NODE && fn_uses_sret(st->ir, rnode);
	uint8_t origin = st->ir->origins[st->start + k];
	int reset_destroy = origin == IR_ORIGIN_RESET_DESTROY;
	int reset_init = origin == IR_ORIGIN_RESET_INIT;

	cx.dyn_destroy = ind && (origin == IR_ORIGIN_DYN_DESTROY
			|| origin == IR_ORIGIN_RESET_DESTROY);
	if (ind) touch_reg(st, in->src1, k);
	retarget_destroy_call(st, fn, in);
	uint32_t reset_arg = pending_arg0(st, 0);
	int32_t reset_drop_id = reset_destroy
			? reset_arg_ident(st, reset_arg) : -1;

	if (reset_init) reset_prepare_init(st, &cx, reset_arg);
	if (call_skip_defer_clone(st, &cx)) return;
	if (call_skip_dropped_destroy(st, &cx)) return;
	st->in_args = 1;
	call_apply_args(&cx);
	if (reset_drop_id >= 0)
		fire_drop_defers(st, reset_drop_id, reset_arg, k, 1);
	track_assign_init(st, fn, &cx, k);
	if (fn) apply_field_transfers(st, fn, k);
	if (fn) apply_release_records(st, fn, k);
	mark_indirect_args(st, &cx, ind);
	call_tail(st, &cx, ind);
}
