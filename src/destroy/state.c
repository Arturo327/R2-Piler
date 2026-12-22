#include "destroy/analysis.h"

void *alloc_bytes (IR *ir, uint64_t n)
{
	void *p = arena_alloc(ir->arena, n ? (size_t)n : 1);

	memset(p, 0, n ? (size_t)n : 1);
	return p;
}

int32_t *alloc_minus1 (IR *ir, uint32_t n)
{
	int32_t *p = arena_alloc(ir->arena, sizeof(int32_t) * (n ? n : 1));

	for (uint32_t i = 0; i < n; i++) p[i] = -1;
	return p;
}

void repr_clear (Repr *r)
{
	r->prov = -1;
	r->derived = -1;
	r->alias = -1;
	r->load_root = -1;
	r->alias_off = 0;
	r->load_off = 0;
	r->const_val = 0;
	r->class_ret = -1;
	r->gref = -1;
	r->origin = -1;
	r->fn_of = -1;
	r->is_const = 0;
	r->dead = 0;
	r->may_dead = 0;
	r->from_call = 0;
	r->cast_loss = 0;
	r->dyn_off = 0;
	r->addr_global = 0;
}

int repr_eq (const Repr *a, const Repr *b)
{
	if (a->prov != b->prov || a->derived != b->derived || a->alias != b->alias)
		return 0;
	if (a->alias_off != b->alias_off || a->load_root != b->load_root)
		return 0;
	if (a->load_off != b->load_off || a->is_const != b->is_const) return 0;
	if (a->class_ret != b->class_ret || a->dead != b->dead) return 0;
	if (a->may_dead != b->may_dead || a->from_call != b->from_call) return 0;
	if (a->cast_loss != b->cast_loss) return 0;
	if (a->dyn_off != b->dyn_off) return 0;
	if (a->gref != b->gref || a->addr_global != b->addr_global) return 0;
	if (a->origin != b->origin || a->fn_of != b->fn_of) return 0;
	return !a->is_const || a->const_val == b->const_val;
}

void destroy_init_state (FnState *st, Repr *regs, uint32_t *use, int32_t *roots)
{
	for (uint32_t i = 0; i < st->nn; i++) repr_clear(regs + i);
	memset(use, 0, sizeof(uint32_t) * st->nn);
	memset(roots, 0xFF, sizeof(int32_t) * st->nn);
}

int fn_runs_once (IR *ir, uint32_t f)
{
	IRFn *fn = ir->fns + f;

	if (f == ir->init_fn) return 1;
	return fn->len == 4 && memcmp(fn->name, "main", 4) == 0;
}


static int32_t ident_family_root (FnState *st, int32_t id)
{
	for (int hop = 0; hop < 64 && id >= 0; hop++) {
		int32_t up = st->d->idents[id].alias_of;

		if (up < 0 || up == id) break;
		id = up;
	}
	return id;
}

static int same_family_ident (FnState *st, int32_t a, int32_t b)
{
	return a >= 0 && b >= 0
			&& ident_family_root(st, a) == ident_family_root(st, b);
}

int reg_used_after (FnState *st, uint32_t r, uint32_t k)
{
	for (uint32_t u = k + 1; u < st->bend; u++) {
		IRInstr *in = st->ir->instrs + st->start + u;

		if (in->dst == r) break;
		if (in->src1 == r || in->src2 == r
				|| (in->op == IR_SELECT && in->cond == r))
			return 1;
	}
	return 0;
}

static int reg_held_later (FnState *st, uint32_t r, uint32_t k)
{
	if (st->regs[r].dead) return 0;
	if (reg_used_after(st, r, k)) return 1;
	if (st->block_of && st->block_of[k] < st->block_n)
		return reg_live_out(st, st->block_of[k], r);
	return 0;
}

static int family_held_after (FnState *st, int32_t id, uint32_t excl, int use_excl, uint32_t k)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (use_excl && r == excl) continue;
		if (!reg_held_later(st, r, k)) continue;
		int32_t j = st->regs[r].prov >= 0 ? st->regs[r].prov : st->regs[r].derived;

		if (j >= 0 && same_family_ident(st, j, id)) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (!use_excl || st->cells[i].root != excl)
				&& same_family_ident(st, (int32_t)st->cells[i].ident, id))
			return 1;
	return 0;
}

static int holder_after (FnState *st, int32_t id, uint32_t excl, int use_excl, uint32_t k)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (use_excl && r == excl) continue;
		if (!reg_held_later(st, r, k)) continue;
		if (st->regs[r].prov == id || st->regs[r].derived == id) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	return 0;
}

int has_other_holder (FnState *st, int32_t id, uint32_t excl)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (r == excl) continue;
		if (!st->regs[r].dead && (st->regs[r].prov == id || st->regs[r].derived == id))
			return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	return 0;
}

int has_holder (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (!st->regs[r].dead && (st->regs[r].prov == id || st->regs[r].derived == id))
			return 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	return 0;
}

int holder_live_after (FnState *st, int32_t id, uint32_t excl, uint32_t k)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		if (r == excl || st->regs[r].dead) continue;
		if (st->regs[r].prov != id && st->regs[r].derived != id) continue;
		if (reach_use(st, st->block_of[k], k, r)) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && st->cells[i].root != excl
				&& (int32_t)st->cells[i].ident == id)
			return 1;
	return 0;
}

static void ident_cap_warn (FnState *st, uint32_t k)
{
	Destroyer *d = st->d;

	if (d->ident_cap_warned) return;
	d->ident_cap_warned = 1;
	uint16_t line = 1;
	if (st->start + k < st->ir->instr_count
			&& st->ir->instrs[st->start + k].line)
		line = st->ir->instrs[st->start + k].line;
	error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, 1, 1 },
			"ownership analysis ran out of identities;"
			" automatic destruction skipped for some values");
}

static int child_local_ok (FnState *st, int32_t id)
{
	if (id < (int32_t)st->ident_mark) return 0;
	uint32_t off = (uint32_t)(id - (int32_t)st->ident_mark);

	return off < st->child_cap;
}

static void child_grow (FnState *st, uint32_t need)
{
	uint32_t new_cap = st->child_cap ? st->child_cap : 16;

	while (new_cap < need) new_cap *= 2;
	int32_t *head = alloc_minus1(st->ir, new_cap);
	int32_t *next = alloc_minus1(st->ir, new_cap);
	int32_t *prev = alloc_minus1(st->ir, new_cap);
	if (st->child_cap) {
		memcpy(head, st->child_head, sizeof(int32_t) * st->child_cap);
		memcpy(next, st->child_next, sizeof(int32_t) * st->child_cap);
		memcpy(prev, st->child_prev, sizeof(int32_t) * st->child_cap);
	}
	st->child_head = head;
	st->child_next = next;
	st->child_prev = prev;
	st->child_cap = new_cap;
}

static void child_ensure (FnState *st, int32_t id)
{
	if (id < (int32_t)st->ident_mark) return;
	uint32_t need = (uint32_t)(id - (int32_t)st->ident_mark) + 1;

	if (need > st->child_cap) child_grow(st, need);
}

static void child_unlink (FnState *st, int32_t id)
{
	Ident *p = st->d->idents + id;
	int32_t old = p->alias_of;

	if (old < 0 || !child_local_ok(st, id)) return;
	int32_t off = id - (int32_t)st->ident_mark;
	int32_t prev = st->child_prev[off];
	int32_t next = st->child_next[off];

	if (prev >= 0 && child_local_ok(st, prev))
		st->child_next[prev - (int32_t)st->ident_mark] = next;
	else if (child_local_ok(st, old))
		st->child_head[old - (int32_t)st->ident_mark] = next;
	if (next >= 0 && child_local_ok(st, next))
		st->child_prev[next - (int32_t)st->ident_mark] = prev;
	st->child_prev[off] = -1;
	st->child_next[off] = -1;
}

static void child_link (FnState *st, int32_t id, int32_t parent)
{
	if (parent < 0 || !child_local_ok(st, id) || !child_local_ok(st, parent))
		return;
	int32_t off = id - (int32_t)st->ident_mark;
	int32_t poff = parent - (int32_t)st->ident_mark;
	int32_t head = st->child_head[poff];

	st->child_prev[off] = -1;
	st->child_next[off] = head;
	if (head >= 0 && child_local_ok(st, head))
		st->child_prev[head - (int32_t)st->ident_mark] = id;
	st->child_head[poff] = id;
}

void set_alias_of (FnState *st, int32_t id, int32_t parent)
{
	if (id < 0) return;
	child_ensure(st, id);
	if (parent >= 0) child_ensure(st, parent);
	Ident *p = st->d->idents + id;

	if (p->alias_of == parent) return;
	child_unlink(st, id);
	p->alias_of = parent;
	child_link(st, id, parent);
}

int32_t first_alias_child (FnState *st, int32_t id)
{
	if (!child_local_ok(st, id)) return -1;
	return st->child_head[id - (int32_t)st->ident_mark];
}

int32_t next_alias_child (FnState *st, int32_t id)
{
	if (!child_local_ok(st, id)) return -1;
	return st->child_next[id - (int32_t)st->ident_mark];
}

int32_t new_ident (FnState *st, uint8_t kind, uint32_t k, uint32_t root)
{
	Destroyer *d = st->d;

	if (d->ident_count >= d->ident_cap) {
		ident_cap_warn(st, k);
		return -1;
	}
	int32_t id = (int32_t)d->ident_count++;
	Ident *p = d->idents + id;

	memset(p, 0, sizeof(*p));
	p->alias_of = -1;
	p->desc_root = -1;
	p->pre_release = -1;
	p->fn = st->fidx;
	p->kind = kind;
	p->birth = k;
	p->last_use = k;
	p->root = root;
	p->destroy_sym = NO_SYMBOL;
	p->birth_line = 1;
	p->birth_col = 1;
	if (st->start + k < st->ir->instr_count) {
		IRInstr *in = st->ir->instrs + st->start + k;

		if (in->line) p->birth_line = in->line;
		if (st->ir->origin_ids) {
			uint32_t node = st->ir->origin_ids[st->start + k];

			if (node && node < st->ir->ast->count) {
				if (!in->line) p->birth_line = st->ir->ast->nodes[node].line;
				p->birth_col = st->ir->ast->nodes[node].col;
			}
		}
	}
	return id;
}

void touch_ident (FnState *st, int32_t id, uint32_t k)
{
	if (id < 0) return;
	Ident *p = st->d->idents + id;

	if (k > p->last_use) p->last_use = k;
	if (p->kind != IDENT_GLOBAL) return;
	if (p->last_fn != st->fidx && (!fn_runs_once(st->ir, p->last_fn)
			|| !fn_runs_once(st->ir, st->fidx))) p->multi = 1;
	p->last_fn = st->fidx;
}

IdentVol *ident_vol_snap (FnState *st, uint32_t *n)
{
	Destroyer *d = st->d;
	uint32_t count = d->ident_count > st->ident_mark
			? d->ident_count - st->ident_mark : 0;
	IdentVol *snap = alloc_bytes(st->ir, sizeof(IdentVol) * (count ? count : 1));

	*n = count;
	for (uint32_t i = 0; i < count; i++) {
		Ident *p = d->idents + st->ident_mark + i;
		IdentVol *v = snap + i;

		v->escaped = p->escaped;
		v->released = p->released;
		v->dropped = p->dropped;
		v->warned = p->warned;
		v->unproven = p->unproven;
		v->exit_scheduled = p->exit_scheduled;
		v->returned = p->returned;
		v->may_null = p->may_null;
		v->may_released = p->may_released;
		v->pointee_owned = p->pointee_owned;
		v->in_container = p->in_container;
		v->escape_why = p->escape_why;
	}
	return snap;
}

static void ident_vol_zero (Ident *p)
{
	p->escaped = 0;
	p->released = 0;
	p->dropped = 0;
	p->warned = 0;
	p->unproven = 0;
	p->exit_scheduled = 0;
	p->returned = 0;
	p->may_null = 0;
	p->may_released = 0;
	p->pointee_owned = 0;
	p->in_container = 0;
	p->escape_why = 0;
}

void ident_vol_restore (FnState *st, IdentVol *snap, uint32_t n)
{
	Destroyer *d = st->d;

	for (uint32_t i = st->ident_mark; i < d->ident_count; i++) {
		Ident *p = d->idents + i;
		IdentVol *v;

		if (i - st->ident_mark >= n) {
			ident_vol_zero(p);
			continue;
		}
		v = snap + (i - st->ident_mark);
		p->escaped = v->escaped;
		p->released = v->released;
		p->dropped = v->dropped;
		p->warned = v->warned;
		p->unproven = v->unproven;
		p->exit_scheduled = v->exit_scheduled;
		p->returned = v->returned;
		p->may_null = v->may_null;
		p->may_released = v->may_released || p->may_released;
		p->pointee_owned = v->pointee_owned;
		p->in_container = v->in_container;
		p->escape_why = v->escape_why;
	}
}

void touch_root (FnState *st, uint32_t root, uint32_t k)
{
	if (!(root < st->nn)) return;
	int32_t id = st->root_init[root];

	if (id >= 0) touch_ident(st, id, k);
	st->use_k[root] = k;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 0 && st->cells[i].root == root)
			st->cells[i].use_k = k;
}

void escape_root (FnState *st, uint32_t root)
{
	if (!(root < st->nn)) return;
	if (st->root_init[root] >= 0) st->d->idents[st->root_init[root]].escaped = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root) st->d->idents[st->cells[i].ident].escaped = 1;
}

void escape_ident (Destroyer *d, int32_t id, uint8_t why)
{
	if (id < 0) return;
	Ident *p = d->idents + id;

	if (!p->escape_why) p->escape_why = why;
	p->escaped = 1;
}

void escape_repr (FnState *st, Repr *r, int32_t *roots)
{
	uint8_t why = r->cast_loss ? ESC_WHY_CAST : ESC_WHY_NONE;

	

	escape_ident(st->d, r->prov, why);
	escape_ident(st->d, r->derived, why);
	escape_ident(st->d, r->gref, why);
	if (r->alias >= 0 && roots[r->alias] >= 0)
		escape_ident(st->d, roots[r->alias], why);
}

void escape_arg (FnState *st, Repr *r, int cells, uint32_t reg)
{
	escape_repr(st, r, st->root_init);
	if (!cells) return;
	if (r->alias >= 0) escape_root(st, (uint32_t)r->alias);
	int32_t oroot = r->origin >= 0 ? r->origin : (int32_t)reg;
	int32_t lroot = r->load_root;

	if (lroot >= 0 && (uint32_t)lroot < st->nn)
		lroot = (int32_t)slice_canon_root(st, (uint32_t)lroot);
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((st->cells[i].space == 1 || st->cells[i].space == 2)
				&& ((int32_t)st->cells[i].root == oroot
					|| (int32_t)st->cells[i].root == lroot))
			st->d->idents[st->cells[i].ident].escaped = 1;
}

int32_t value_ident (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return -1;
	Repr *r = st->regs + reg;

	if (r->dead) return -1;
	return r->prov >= 0 ? r->prov : r->derived;
}

int32_t global_ident (FnState *st, uint32_t g, uint32_t k)
{
	Destroyer *d = st->d;

	if (st->summary || g >= d->global_count) return -1;
	int32_t id = d->global_ids[g];

	if (id < 0) {
		id = new_ident(st, IDENT_GLOBAL, k, g);
		if (id < 0) return -1;
		IRGlobal *gl = st->ir->globals + g;
		Ident *p = d->idents + id;

		p->global = 1;
		p->pub = gl->is_pub;
		p->is_const = gl->is_const;
		p->foreign = gl->is_extern;
		p->last_fn = st->fidx;
		if (gl->owns_heap) p->owned = 1;
		p->release_sym = gl->release_sym;
		d->global_ids[g] = id;
	}
	touch_ident(st, id, k);
	return id;
}

const char *local_name (FnState *st, uint32_t reg, uint16_t *len)
{
	if (reg >= st->nn || !st->reg_names || !st->reg_names[reg]) return NULL;
	*len = st->reg_name_lens[reg];
	return st->reg_names[reg];
}

static int reg_names_prepare (FnState *st)
{
	uint32_t n = st->nn ? st->nn : 1;

	if (st->fn->reg_names) {
		st->reg_names = st->fn->reg_names;
		st->reg_name_lens = st->fn->reg_name_lens;
		return 1;
	}
	st->reg_names = arena_alloc(st->root_arena, sizeof(const char *) * n);
	st->reg_name_lens = arena_alloc(st->root_arena, sizeof(uint16_t) * n);
	memset(st->reg_names, 0, sizeof(const char *) * n);
	memset(st->reg_name_lens, 0, sizeof(uint16_t) * n);
	return 0;
}

void setup_reg_names (FnState *st)
{
	IR *ir = st->ir;
	uint32_t decl = st->fn->decl;
	uint32_t sp = 0;

	if (reg_names_prepare(st)) return;
	if (!ir->ast || decl == NO_NODE || decl >= ir->ast->count) return;
	uint32_t *stack = arena_alloc(ir->arena, sizeof(uint32_t) * (ir->ast->count + 1));
	stack[sp++] = decl;
	while (sp) {
		uint32_t n = stack[--sp];
		ASTNode *node = ir->ast->nodes + n;

		if (node->sym != NO_SYMBOL) {
			Symbol *s = ir->symtab->symbols + node->sym;

			if ((s->kind == SYMBOL_VAR || s->kind == SYMBOL_PARAM)
					&& s->depth && s->name && s->ir_id < st->nn
					&& !st->reg_names[s->ir_id]) {
				st->reg_names[s->ir_id] = s->name;
				st->reg_name_lens[s->ir_id] = s->len;
			}
		}
		for (uint32_t k = node->child; k != NO_NODE;
				k = ir->ast->nodes[k].next_bro)
			stack[sp++] = k;
	}
	st->fn->reg_names = st->reg_names;
	st->fn->reg_name_lens = st->reg_name_lens;
}

const char *ident_name (FnState *st, int32_t id, uint16_t *len)
{
	Ident *p = st->d->idents + id;

	if (p->global && p->root < st->ir->global_count) {
		IRGlobal *g = st->ir->globals + p->root;

		*len = g->len;
		return g->name;
	}
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id) {
			const char *name = local_name(st, r, len);

			if (name) return name;
		}
	return NULL;
}

int reg_agg_addr (FnState *st, uint32_t root)
{
	if (root >= st->nn || !st->regs[root].addr_global) return 0;
	int32_t gref = st->regs[root].gref;

	if (gref < 0 || (uint32_t)gref >= st->d->ident_count) return 0;
	uint32_t gi = st->d->idents[gref].root;

	if (gi >= st->ir->global_count) return 0;
	TypeKind k = type_kind(type_repr(st->ir->globals[gi].type));
	return k == TK_STRUCT || k == TK_ARRAY || k == TK_SLICE || k == TK_CLASS;
}

int is_cell_root (FnState *st, uint32_t root)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_SLICE) return 1;
	if (type_kind(t) == TK_ARRAY && types[t].base == TYPE_u64) return 1;
	return reg_agg_addr(st, root);
}

int cell_space (FnState *st, uint32_t root, int local)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_PTR) return local;
	if (type_kind(t) == TK_SLICE) return 1;
	if (type_kind(t) == TK_STRUCT) return 1;
	if (type_kind(t) != TK_ARRAY) return 0;
	if (types[t].base == TYPE_u64) return 1;
	TypeId elem = type_repr(types[t].base);

	return type_kind(elem) == TK_PTR || type_kind(elem) == TK_CLASS
			|| type_is_aggregate(elem);
}

int type_ptr_compat (TypeId a, TypeId b)
{
	uint32_t off;

	a = type_repr(a);
	b = type_repr(b);
	if (a == b) return 1;
	if (type_kind(a) == TK_PTR && type_kind(b) == TK_PTR) {
		TypeId ca = type_repr(types[a].base);
		TypeId cb = type_repr(types[b].base);

		if (type_kind(ca) != TK_CLASS || type_kind(cb) != TK_CLASS) return 0;
		return type_class_offset(ca, cb, &off)
				|| type_class_offset(cb, ca, &off);
	}
	if (type_kind(a) == TK_CLASS && type_kind(b) == TK_CLASS)
		return type_class_offset(a, b, &off)
				|| type_class_offset(b, a, &off);
	return 0;
}

uint32_t class_sym_of (Destroyer *d, TypeId t)
{
	if (type_kind(t) == TK_PTR) t = types[t].base;
	if (type_kind(t) != TK_CLASS) return NO_SYMBOL;
	return class_destroy_sym(d, t);
}

int32_t find_cell (FnState *st, uint32_t root, int64_t off, uint8_t space)
{
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && st->cells[i].root == root && st->cells[i].off == off
				&& st->cells[i].space == space)
			return (int32_t)i;
	return -1;
}

uint32_t list_next_after (uint32_t *starts, uint32_t *list, uint32_t reg, uint32_t from)
{
	uint32_t lo = starts[reg];
	uint32_t hi = starts[reg + 1];

	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;

		if (list[mid] <= from) lo = mid + 1;
		else hi = mid;
	}
	return lo < starts[reg + 1] ? list[lo] : NO_NODE;
}

static uint32_t death_find_use (FnState *st, uint32_t from, uint32_t reg)
{
	if (reg >= st->nn || !st->use_start || !st->def_start) return NO_NODE;
	uint32_t use = list_next_after(st->use_start, st->use_list, reg, from);
	uint32_t def = list_next_after(st->def_start, st->def_list, reg, from);
	if (use == NO_NODE || use >= st->bend) return NO_NODE;
	if (def != NO_NODE && def < use) return NO_NODE;
	return use;
}

static int death_loc_match (IRInstr *ld, IRInstr *st)
{
	if (ld->op == IR_LD_GLOBAL)
		return st->op == IR_STR_GLOBAL && st->target == ld->target;
	if (ld->op == IR_LD_LOCAL)
		return st->op == IR_STR_LOCAL && st->src1 == ld->src1
				&& st->imm64 == ld->imm64;
	if (ld->op == IR_LD_PTR)
		return st->op == IR_STR_PTR && st->src1 == ld->src1
				&& st->imm64 == ld->imm64;
	return 0;
}

typedef struct DeathSlice {
	FnState *st;
	uint32_t f;
	uint32_t fallback;
	uint16_t line;
	IRInstr *ld;
} DeathSlice;

static uint32_t death_slice_end (DeathSlice *ds)
{
	FnState *st = ds->st;
	IR *ir = st->ir;
	uint32_t e = ds->f;

	while (e + 1 < st->bend) {
		uint32_t at = st->start + e + 1;
		uint32_t d = ir->instrs[st->start + e].dst;
		uint32_t nf;

		if (ir->instrs[at].op == IR_LABEL) break;
		if (ir->instrs[st->start + e].op == IR_ARG) {
			uint32_t g = e;

			while (g < st->bend && ir->instrs[st->start + g].op == IR_ARG)
				g++;
			if (g >= st->bend || ir->instrs[st->start + g].line != ds->line)
				break;
			e = g;
			continue;
		}
		if (ir->origins && ir->origins[at] == IR_ORIGIN_DEFER_CLONE) {
			e++;
			continue;
		}
		if (d == NO_REG) break;
		nf = death_find_use(st, e, d);
		if (nf == NO_NODE || ir->instrs[st->start + nf].line != ds->line) break;
		e = nf;
	}
	if (e > ds->fallback && death_loc_match(ds->ld, ir->instrs + st->start + e))
		return e;
	return ds->fallback;
}

static uint32_t load_use_after (FnState *st, uint32_t d, uint32_t reg, uint32_t point)
{
	if (reg >= st->nn || !st->load_pos || !st->use_start)
		return death_find_use(st, point, reg);
	int32_t pos = st->load_pos[d];

	if (pos < 0) return death_find_use(st, point, reg);
	uint32_t end = st->use_start[reg + 1];
	uint32_t p = (uint32_t)pos;

	while (p < end && st->use_list[p] <= point) p++;
	if (p >= end) return NO_NODE;
	uint32_t f = st->use_list[p];

	if (f >= st->bend) return NO_NODE;
	if (p > (uint32_t)pos) {
		uint32_t def = list_next_after(st->def_start, st->def_list, reg, point);

		if (def != NO_NODE && def < f) return NO_NODE;
	}
	return f;
}

static void death_chain_advance (FnState *st, uint32_t *point)
{
	IR *ir = st->ir;
	uint16_t line = ir->instrs[st->start + *point].line;
	int changed = 1;

	while (changed) {
		changed = 0;
		for (uint32_t d = st->bstart; d <= *point; d++) {
			IRInstr *def = ir->instrs + st->start + d;

			if (def->op != IR_LD_GLOBAL && def->op != IR_LD_PTR
				&& def->op != IR_LD_LOCAL)
				continue;
			uint32_t reg = def->dst;

			if (reg == NO_REG || reg >= st->nn) continue;
			uint32_t redef = st->def_start
				? list_next_after(st->def_start, st->def_list, reg, d)
				: NO_NODE;

			if (redef != NO_NODE && redef <= *point) continue;
			uint32_t f = load_use_after(st, d, reg, *point);
			if (f == NO_NODE || ir->instrs[st->start + f].line != line)
				continue;
			DeathSlice ds = { .st = st, .f = f, .fallback = *point };
			ds.line = line;
			ds.ld = def;
			uint32_t end = death_slice_end(&ds);
			if (end > *point) {
				*point = end;
				changed = 1;
			}
		}
	}
}

static void death_point (FnState *st, uint32_t u, uint32_t *point, uint8_t *before)
{
	*point = u;
	*before = 0;
	if (u < st->bstart || u >= st->bend) {
		*point = st->bend - 1;
		*before = 1;
	}
	while (*point + 1 < st->bend && st->ir->instrs[st->start + *point].op == IR_ARG)
		(*point)++;
	death_chain_advance(st, point);
	uint8_t op = st->ir->instrs[st->start + *point].op;

	if (op == IR_JMP || op == IR_JZ || op == IR_JNZ || op == IR_JMP_TBL
			|| op == IR_RET || op == IR_RETHI)
		*before = 1;
	else if (op == IR_LABEL)
		*before = 0;
	while (*before && *point > st->bstart
			&& st->ir->instrs[st->start + *point - 1].op == IR_ARG)
		(*point)--;
}

uint32_t death_point_of (FnState *st, uint32_t u, uint8_t *before)
{
	uint32_t point = u;

	death_point(st, u, &point, before);
	return point;
}

static uint32_t row_hash_of (RowKey *k)
{
	uint32_t h = k->fn * 2654435761u;

	h ^= k->ident + 0x9E3779B9u + (h << 6) + (h >> 2);
	h ^= k->point + 0x9E3779B9u + (h << 6) + (h >> 2);
	h ^= k->defer * 40503u;
	h ^= (uint32_t)k->mode * 0x85EBCA6Bu ^ (uint32_t)k->before;
	return h;
}

static int row_key_eq (RowKey *a, RowKey *b)
{
	if (a->mode != b->mode || a->fn != b->fn || a->ident != b->ident
			|| a->point != b->point)
		return 0;
	if (a->mode == ROW_KEY_FULL)
		return a->defer == b->defer && a->before == b->before;
	return 1;
}

static uint32_t row_hash_slot (RowKey *tab, uint32_t cap, RowKey *key)
{
	uint32_t i = row_hash_of(key) & (cap - 1);

	while (tab[i].used && !row_key_eq(tab + i, key))
		i = (i + 1) & (cap - 1);
	return i;
}

static void row_hash_grow (FnState *st)
{
	RowKey *old = st->row_hash;
	uint32_t old_cap = st->row_hash_cap;
	uint32_t new_cap = old_cap * 2;
	RowKey *fresh = alloc_bytes(st->ir, sizeof(RowKey) * new_cap);

	for (uint32_t i = 0; i < old_cap; i++) {
		if (!old[i].used) continue;
		fresh[row_hash_slot(fresh, new_cap, old + i)] = old[i];
	}
	st->row_hash = fresh;
	st->row_hash_cap = new_cap;
}

static void row_hash_put (FnState *st, RowKey *key)
{
	if (st->row_hash_dirty) return;
	if (!st->row_hash) {
		st->row_hash_cap = 64;
		st->row_hash = alloc_bytes(st->ir, sizeof(RowKey) * st->row_hash_cap);
	}
	if ((st->row_hash_n + 1) * 10 > st->row_hash_cap * 7) row_hash_grow(st);
	uint32_t i = row_hash_slot(st->row_hash, st->row_hash_cap, key);

	if (!st->row_hash[i].used) {
		st->row_hash[i] = *key;
		st->row_hash[i].used = 1;
		st->row_hash_n++;
	}
}

static void row_hash_add_row (FnState *st, int32_t id, uint32_t point)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.mode = ROW_KEY_TRIPLE };

	row_hash_put(st, &key);
	if (point < st->count) {
		key.mode = ROW_KEY_BLOCK;
		key.point = st->block_of[point];
		row_hash_put(st, &key);
	}
}

static void row_hash_add_full (FnState *st, uint32_t defer, int32_t id, uint32_t point, uint8_t before)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.defer = defer, .mode = ROW_KEY_FULL, .before = before };

	row_hash_put(st, &key);
}

static void row_hash_rebuild (FnState *st)
{
	st->row_hash_dirty = 0;
	if (!st->row_hash) {
		st->row_hash_cap = 64;
		st->row_hash = alloc_bytes(st->ir, sizeof(RowKey) * st->row_hash_cap);
	}
	memset(st->row_hash, 0, sizeof(RowKey) * st->row_hash_cap);
	st->row_hash_n = 0;
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn != st->fidx) continue;
		row_hash_add_row(st, (int32_t)in->ident, in->point);
		if (in->defer != NO_DEFER)
			row_hash_add_full(st, in->defer, (int32_t)in->ident,
					in->point, in->before);
	}
}

static int row_hash_has (FnState *st, RowKey *key)
{
	if (st->row_hash_dirty) row_hash_rebuild(st);
	if (!st->row_hash) return 0;
	uint32_t i = row_hash_of(key) & (st->row_hash_cap - 1);

	while (st->row_hash[i].used) {
		if (row_key_eq(st->row_hash + i, key)) return 1;
		i = (i + 1) & (st->row_hash_cap - 1);
	}
	return 0;
}

int row_hash_has_point (FnState *st, uint32_t point, int32_t id)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.mode = ROW_KEY_TRIPLE };

	return row_hash_has(st, &key);
}

int row_hash_has_block (FnState *st, uint32_t b, int32_t id)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = b,
			.mode = ROW_KEY_BLOCK };

	return row_hash_has(st, &key);
}

static void row_point_fix (FnState *st, RowSpec *r)
{
	uint32_t point = r->point;

	if (point >= st->count) return;
	IRInstr *in = st->ir->instrs + st->start + point;
	if (r->before && (in->op == IR_CALL || in->op == IR_CALL_IND
			|| in->op == IR_ARG)) {
		while (point > 0 && st->ir->instrs[st->start + point - 1].op == IR_ARG)
			point--;
	} else if (!r->before && in->op == IR_ARG) {
		while (point < st->count
				&& st->ir->instrs[st->start + point].op == IR_ARG)
			point++;
	}
	r->point = point;
}

void add_row (FnState *st, RowSpec *r)
{
	Destroyer *d = st->d;

	row_point_fix(st, r);
	if (d->insert_count >= d->insert_cap) {
		if (!d->insert_cap_warned) {
			d->insert_cap_warned = 1;
			error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ 1, 1, 1 },
					"ownership analysis ran out of insertion points;"
					" automatic destruction skipped for some values");
		}
		return;
	}
	if (d->idents[r->id].kind == IDENT_PARAM && !d->idents[r->id].owned) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = st->fidx;
	ins->point = r->point;
	ins->ident = (uint32_t)r->id;
	ins->reg = r->reg;
	ins->birth = d->idents[r->id].birth;
	ins->off = r->off;
	ins->before = r->before;
	ins->cell = r->cell;
	ins->global = 0;
	ins->space = r->space;
	ins->edge = 0;
	ins->skip_destroy = 0;
	ins->sticky = r->sticky;
	ins->defer = NO_DEFER;
	ins->dyn_kill = 0;
	ins->dyn_reg = NO_REG;
	ins->dyn_type = TYPE_VOID;
	ins->guard = r->guard;
	row_hash_add_row(st, r->id, r->point);
}

static int defer_row_exists (FnState *st, uint32_t idx, int32_t id, uint32_t point, uint8_t before)
{
	RowKey key = { .fn = st->fidx, .ident = (uint32_t)id, .point = point,
			.defer = idx, .mode = ROW_KEY_FULL, .before = before };

	return row_hash_has(st, &key);
}

static int ident_referenced (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (!st->regs[r].dead && (st->regs[r].prov == id || st->regs[r].derived == id))
			return 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead && (int32_t)st->cells[i].ident == id) return 1;
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->root_init[r] == id || st->root_ids[r] == id) return 1;
	return 0;
}

static int alias_ref_child (FnState *st, int32_t id, int32_t excl, int32_t j)
{
	if (j < (int32_t)st->ident_mark || j == excl) return 0;
	Ident *c = st->d->idents + j;

	return c->fn == st->fidx && c->alias_of == id
			&& !c->dropped && !c->exit_scheduled;
}

static int has_referenced_alias (FnState *st, int32_t id, int32_t excl)
{
	for (uint32_t r = 0; r < st->nn; r++) {
		Repr *rp = st->regs + r;

		if (rp->dead) continue;
		if (alias_ref_child(st, id, excl, rp->prov)) return 1;
		if (alias_ref_child(st, id, excl, rp->derived)) return 1;
	}
	for (uint32_t i = 0; i < st->ncell; i++)
		if (!st->cells[i].dead
				&& alias_ref_child(st, id, excl, (int32_t)st->cells[i].ident))
			return 1;
	for (uint32_t r = 0; r < st->nn; r++) {
		if (alias_ref_child(st, id, excl, st->root_init[r])) return 1;
		if (alias_ref_child(st, id, excl, st->root_ids[r])) return 1;
	}
	return 0;
}

int has_live_alias (FnState *st, int32_t id)
{
	Destroyer *d = st->d;

	for (int32_t j = first_alias_child(st, id); j >= 0; j = next_alias_child(st, j)) {
		Ident *c = d->idents + j;

		if (c->alias_of == id && !c->dropped && !c->exit_scheduled) return 1;
	}
	return 0;
}

int alias_exit_pending (FnState *st, int32_t id, uint32_t k)
{
	Destroyer *d = st->d;

	for (int32_t j = first_alias_child(st, id); j >= 0; j = next_alias_child(st, j)) {
		Ident *c = d->idents + j;

		if (c->alias_of != id || c->dropped) continue;
		if (c->exit_scheduled) return 1;
		if (!ident_referenced(st, j)) continue;
		if (c->root >= st->nn
				|| !reg_live_out(st, st->block_of[k], c->root))
			return 1;
	}
	return 0;
}

typedef struct DeferRowCtx {
	RowSpec *r;
	int32_t id;
	int32_t aid;
	Ident *p;
	uint32_t bc;
	int releases;
	int escapes;
	int drops;
} DeferRowCtx;

static int defer_snap_same_root (FnState *st, IRDefer *df, uint32_t s, int32_t id)
{
	int32_t snap = st->snap_ident[s];

	if (!df->smart || snap < 0 || id < 0) return 0;
	if (df->var_reg >= st->nn) return 0;
	if (type_kind(type_repr(st->fn->reg_types[df->var_reg])) != TK_CLASS)
		return 0;
	Ident *sp = st->d->idents + snap;
	Ident *dp = st->d->idents + id;

	return sp->kind == IDENT_STACK && dp->kind == IDENT_STACK
			&& sp->root == df->var_reg && dp->root == df->var_reg;
}

static int add_defer_row_one (FnState *st, DeferRowCtx *cx, uint32_t s)
{
	uint32_t idx = st->defer_list[s];
	IRDefer *df = st->ir->defers + idx;
	int exact = st->snap_ident[s] == cx->id || st->snap_ident[s] == cx->aid;

	if (!df->smart) return 0;
	if (!exact && !defer_snap_same_root(st, df, s, cx->id)) return 0;
	if (!defer_reg_dominates(st, df, cx->r->point, cx->r->before))
		df->conditional = 1;
	else if (!exact) return 0;
	if (cx->aid == cx->id && st->snap_ident[s] == cx->id
			&& has_live_alias(st, cx->id))
		return 0;
	if (df->body_drops) cx->drops = 1;
	if (cx->aid != cx->id && st->snap_ident[s] == cx->aid) {
		if (st->snap_gen[s] != cx->p->alias_gen
				&& !same_family_ident(st, cx->id, cx->aid)) return 0;
		if (has_referenced_alias(st, cx->aid, cx->id)) return 0;
	} else if (cx->aid == cx->id && df->var_reg < st->nn
			&& st->snap_gen[s] != st->root_gen[df->var_reg]) {
		return 0;
	}
	if (defer_row_exists(st, idx, cx->id, cx->r->point, cx->r->before))
		return 0;
	add_row(st, cx->r);
	if (st->d->insert_count == cx->bc) return 0;
	st->d->inserts[st->d->insert_count - 1].defer = idx;
	st->d->inserts[st->d->insert_count - 1].edge = cx->r->edge;
	row_hash_add_full(st, idx, cx->id, cx->r->point, cx->r->before);
	df->fired = 1;
	if (df->body_releases) cx->releases = 1;
	if (df->body_escapes) cx->escapes = 1;
	cx->bc = st->d->insert_count;
	return 1;
}

int add_defer_rows (FnState *st, RowSpec *r, int *blocked)
{
	Destroyer *d = st->d;

	if (blocked) *blocked = 0;
	r->dropped = 0;
	if (d->idents[r->id].escaped || d->idents[r->id].released) return 0;
	int32_t aid = r->id;

	while (d->idents[aid].alias_of >= 0 && aid != d->idents[aid].alias_of)
		aid = d->idents[aid].alias_of;
	DeferRowCtx cx = { .r = r, .id = r->id, .aid = aid, .p = d->idents + r->id };
	int added = 0;

	cx.bc = d->insert_count;
	for (uint32_t s = 0; s < st->defer_n; s++)
		added += add_defer_row_one(st, &cx, s);
	if (cx.releases) d->idents[r->id].released = 1;
	if (cx.drops) {
		d->idents[r->id].dropped = 1;
		r->dropped = 1;
	}
	if (blocked) *blocked = (cx.releases || cx.escapes) != 0;
	return added;
}

int plain_row_exists (FnState *st, RowSpec *r)
{
	row_point_fix(st, r);
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn == st->fidx && in->defer == NO_DEFER
				&& (int32_t)in->ident == r->id && in->point == r->point
				&& in->before == r->before)
			return 1;
	}
	return 0;
}

static int family_row_exists (FnState *st, int32_t id)
{
	for (uint32_t i = st->insert_mark; i < st->d->insert_count; i++) {
		Insertion *in = st->d->inserts + i;

		if (in->fn != st->fidx || in->defer != NO_DEFER) continue;
		if ((int32_t)in->ident == id) continue;
		if (same_family_ident(st, (int32_t)in->ident, id)) return 1;
	}
	return 0;
}

void add_insert (FnState *st, RowSpec *dth)
{
	if (!st->record || dth->id < 0) return;
	if (!dth->force && st->d->idents[dth->id].in_container) return;
	if (!dth->owns) {
		st->d->idents[dth->id].escaped = 1;
		return;
	}
	uint32_t point = dth->point;
	uint8_t before = dth->before;

	if (!before) {
		death_point(st, dth->use_k, &point, &before);
	} else {
		while (point > st->bstart
				&& st->ir->instrs[st->start + point - 1].op == IR_ARG) point--;
	}
	uint32_t bc = st->d->insert_count;
	RowSpec rs = { .id = dth->id, .reg = dth->reg, .cell = dth->cell,
			.off = dth->off, .point = point, .before = before,
			.guard = dth->guard };
	rs.space = dth->space;
	rs.sticky = dth->sticky;
	int blocked = 0;

	add_defer_rows(st, &rs, &blocked);
	if (st->d->insert_count > bc) st->d->idents[dth->id].unproven = 0;
	if (blocked || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	if (has_live_alias(st, dth->id)) return;
	if (family_row_exists(st, dth->id)) return;
	if (plain_row_exists(st, &rs)) return;
	uint32_t ac = st->d->insert_count;

	add_row(st, &rs);
	if (st->d->insert_count > bc && !st->d->idents[dth->id].escaped)
		st->d->idents[dth->id].unproven = 0;
	if (st->d->insert_count > ac && rs.dropped)
		st->d->inserts[st->d->insert_count - 1].skip_destroy = 1;
	if (dth->force && st->d->insert_count > ac)
		st->d->inserts[st->d->insert_count - 1].edge = 1;
}

void kill_reg (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;
	RowSpec dth = {
		.id = r->dead ? -1 : (r->prov >= 0 ? r->prov : r->derived),
		.reg = reg, .off = 0, .use_k = k, .point = k,
		.cell = 0, .before = 1, .owns = r->prov >= 0
	};

	repr_clear(r);
	st->use_k[reg] = k;
	for (uint32_t i = st->ncell; i-- > 0;)
		if (st->cells[i].space == 1 && st->cells[i].root == reg) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	if (dth.id >= 0 && !has_holder(st, dth.id)) {
		if (dth.owns) st->d->idents[dth.id].exit_scheduled = 1;
		add_insert(st, &dth);
	}
}

void kill_cell (FnState *st, uint32_t root, int64_t off, uint32_t k, uint8_t space)
{
	int32_t at = find_cell(st, root, off, space);

	if (at < 0) return;
	RowSpec dth = {
		.id = (int32_t)st->cells[at].ident, .reg = root,
		.off = st->cells[at].off, .use_k = k, .point = k,
		.cell = 1, .before = 1, .owns = 1, .space = space
	};

	st->ncell--;
	st->cells[at] = st->cells[st->ncell];
	int held_exact = holder_after(st, dth.id, root, space == 0, k);
	int held = held_exact || family_held_after(st, dth.id, root, space == 0, k);

	if (!held) {
		st->d->idents[dth.id].exit_scheduled = 1;
		add_insert(st, &dth);
		destroy_mark_dead(st, dth.id);
	} else if (!held_exact) {
		st->d->idents[dth.id].dropped = 1;
	}
}

void put_cell (FnState *st, CellRef *c)
{
	uint32_t root = c->root;
	int64_t off = c->off;
	uint32_t ident = (uint32_t)c->id;
	uint32_t k = c->k;
	uint8_t space = c->space;
	int32_t at = find_cell(st, root, off, space);

	if (at < 0) {
		if (st->ncell >= CELL_CAP) {
			st->d->idents[ident].escaped = 1;
			st->d->idents[ident].unproven = 1;
			return;
		}
		at = (int32_t)st->ncell++;
	}
	st->cells[at].root = root;
	st->cells[at].off = off;
	st->cells[at].ident = ident;
	st->cells[at].use_k = k;
	if (at == (int32_t)st->ncell - 1) st->cells[at].borrowed_slot = -1;
	st->cells[at].birth = k;
	st->cells[at].src_root = 0;
	st->cells[at].dead = 0;
	st->cells[at].space = space;
	st->cells[at].param = 0;
}

int32_t param_slot_of (FnState *st, uint32_t reg)
{
	if (!st->param_regs) return -1;
	for (uint32_t i = 0; i < st->param_n; i++)
		if (st->param_regs[i] == reg) return (int32_t)i;
	return -1;
}

void field_rec_add (FnState *st, FieldRecSpec *r)
{
	uint8_t kind = r->kind;
	uint32_t slot = r->slot;
	int64_t off = r->off;
	TypeId type = r->type;
	const char *release = r->release;
	uint32_t destroy = r->destroy;
	if (!st->summary) return;
	for (uint32_t i = 0; i < st->sum.frec_n; i++)
		if (st->sum.frec_kind[i] == kind && st->sum.frec_slot[i] == slot
				&& st->sum.frec_off[i] == off)
			return;
	if (st->sum.frec_n >= FIELD_REC_CAP) return;
	uint32_t i = st->sum.frec_n++;

	st->sum.frec_kind[i] = kind;
	st->sum.frec_slot[i] = slot;
	st->sum.frec_off[i] = off;
	st->sum.frec_type[i] = type;
	st->sum.frec_release[i] = release;
	st->sum.frec_destroy[i] = destroy;
}

TypeId field_type_at (FnState *st, uint32_t root, int64_t off)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_PTR) t = types[t].base;
	t = type_canon(t);
	if (type_kind(t) != TK_STRUCT && type_kind(t) != TK_CLASS)
		return TYPE_ERROR;
	for (uint16_t i = 0; i < types[t].field_count; i++)
		if ((int64_t)types[t].fields[i].offset == off)
			return types[t].fields[i].type;
	return TYPE_ERROR;
}

void record_transfer (FnState *st, uint32_t root, int64_t off, int32_t id)
{
	int32_t slot = param_slot_of(st, root);

	if (slot < 0 || id < 0) return;
	TypeId ft = field_type_at(st, root, off);

	if (ft == TYPE_ERROR) return;
	Ident *p = st->d->idents + id;

	if (!p->owned && !(p->kind == IDENT_STACK && p->inited
			&& p->destroy_sym != NO_SYMBOL))
		return;
	uint32_t dsym = p->destroy_sym;

	if (dsym == NO_SYMBOL && p->inited && type_kind(ft) == TK_PTR
			&& type_kind(types[ft].base) == TK_CLASS)
		dsym = class_destroy_sym(st->d, types[ft].base);
	FieldRecSpec rs = { .kind = FREC_TRANSFER, .slot = (uint32_t)slot,
			.off = off, .type = ft, .release = p->release_sym, .destroy = dsym };

	field_rec_add(st, &rs);
}

int32_t last_def_before (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn) || !st->def_start) return -1;
	uint32_t lo = st->def_start[reg];
	uint32_t hi = st->def_start[reg + 1];

	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;

		if (st->def_list[mid] < k) lo = mid + 1;
		else hi = mid;
	}
	if (lo == st->def_start[reg]) return -1;
	return (int32_t)st->def_list[lo - 1];
}

int32_t release_root_of (FnState *st, uint32_t reg, uint32_t k, int64_t *off)
{
	int32_t root = -1;
	uint32_t cur = reg;

	for (int hop = 0; hop < 8 && cur < st->nn && root < 0; hop++) {
		Repr *r = st->regs + cur;
		IRInstr *d = NULL;

		if (r->load_root >= 0) {
			root = r->load_root;
			*off += r->load_off;
			break;
		}
		if (r->alias >= 0) {
			root = r->alias;
			*off += r->alias_off;
			break;
		}
		int32_t di = last_def_before(st, cur, k);

		if (di >= 0) d = st->ir->instrs + st->start + (uint32_t)di;
		if (!d) break;
		if ((d->op == IR_ADD || d->op == IR_SUB) && d->src2 < st->nn
				&& st->regs[d->src2].is_const) {
			int64_t delta = st->regs[d->src2].const_val;

			*off += d->op == IR_ADD ? delta : -delta;
			cur = d->src1;
		} else if (d->op == IR_MOVE || d->op == IR_EXTEND || d->op == IR_CVT) {
			cur = d->src1;
		} else if (param_slot_of(st, cur) >= 0) {
			root = (int32_t)cur;
		} else if (r->origin >= 0) {
			cur = (uint32_t)r->origin;
		} else break;
	}
	return root;
}

static int32_t chain_param_slot (FnState *st, int32_t id)
{
	for (int hop = 0; hop < 64 && id >= 0; hop++) {
		Ident *p = st->d->idents + id;
		int32_t slot;

		if ((int32_t)p->root != (int32_t)st->fn->sret) {
			slot = param_slot_of(st, p->root);
			if (slot >= 0) return slot;
		}
		id = p->alias_of;
	}
	return -1;
}

static int32_t release_param_slot (FnState *st, uint32_t root, int64_t off)
{
	int32_t slot = param_slot_of(st, root);
	Repr *r = st->regs + root;

	if (slot < 0 && r->origin >= 0 && (uint32_t)r->origin != st->fn->sret)
		slot = param_slot_of(st, (uint32_t)r->origin);
	if (slot < 0) {
		int32_t at = find_cell(st, root, off, 0);

		if (at >= 0 && st->cells[at].borrowed_slot >= 0)
			slot = st->cells[at].borrowed_slot;
	}
	if (slot < 0 && st->root_init[root] >= 0)
		slot = chain_param_slot(st, st->root_init[root]);
	return slot;
}

void record_rel_site (FnState *st, int32_t id, uint32_t k)
{
	Destroyer *d = st->d;

	if (!st->record || id < 0 || (uint32_t)id >= d->ident_count) return;
	Ident *p = d->idents + id;

	if (p->global || p->fn != st->fidx) return;
	if (k >= st->count || !st->block_of) return;
	uint32_t block = st->block_of[k];
	for (uint32_t i = 0; i < d->rel_site_count; i++)
		if (d->rel_sites[i].id == id && d->rel_sites[i].block == block)
			return;
	if (d->rel_site_count >= d->rel_site_cap) return;
	d->rel_sites[d->rel_site_count].id = id;
	d->rel_sites[d->rel_site_count].block = block;
	d->rel_site_count++;
}

int32_t record_pre_release (FnState *st, int32_t id, const char *sym)
{
	Destroyer *d = st->d;

	if (id < 0 || (uint32_t)id >= d->ident_count) return -1;
	Ident *p = d->idents + id;

	for (int32_t e = p->pre_release; e >= 0; e = d->pre_releases[e].next)
		if (!strcmp(d->pre_releases[e].sym, sym)) return e;
	if (d->pre_release_count >= d->pre_release_cap) return -1;
	uint32_t idx = d->pre_release_count++;

	d->pre_releases[idx].sym = sym;
	d->pre_releases[idx].next = p->pre_release;
	p->pre_release = (int32_t)idx;
	return (int32_t)idx;
}

void record_release (FnState *st, uint32_t reg, uint32_t k)
{
	int64_t off = 0;

	if (!st->summary || !(reg < st->nn)) return;
	int32_t root = release_root_of(st, reg, k, &off);

	if (root < 0 || (uint32_t)root >= st->nn) return;
	int32_t slot = release_param_slot(st, (uint32_t)root, off);

	if (slot < 0) return;
	TypeId ft = field_type_at(st, (uint32_t)root, off);

	if (ft == TYPE_ERROR) ft = st->fn->reg_types[reg];
	FieldRecSpec rs = { .kind = FREC_RELEASE, .slot = (uint32_t)slot,
			.off = off, .type = ft };

	field_rec_add(st, &rs);
}

int destroy_releases_field (FnState *st, TypeId root_type, int64_t off)
{
	TypeId cls = type_canon(root_type);

	if (type_kind(cls) == TK_PTR) cls = type_canon(types[cls].base);
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	uint32_t sym = class_destroy_sym(st->d, cls);

	if (sym == NO_SYMBOL) return 0;
	for (uint32_t f = 0; f < st->ir->fn_count; f++) {
		IRFn *dfn = st->ir->fns + f;
		uint32_t decl = dfn->decl;

		if (decl == NO_NODE || decl >= st->ir->ast->count) continue;
		if (!(st->ir->ast->nodes[decl].flags & NODE_FLAG_DESTROY)) continue;
		if (st->ir->ast->nodes[decl].sym != sym) continue;
		for (uint32_t i = 0; i < dfn->field_rec_count; i++)
			if (dfn->field_rec_kind[i] == FREC_RELEASE
					&& dfn->field_rec_off[i] == off)
				return 1;
	}
	return 0;
}

int32_t pointee_root (FnState *st, uint32_t reg, int64_t *off)
{
	if (!(reg < st->nn)) return -1;
	Repr *r = st->regs + reg;
	TypeKind kind = type_kind(st->fn->reg_types[reg]);

	if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn
			&& (kind == TK_PTR
				|| (kind == TK_INT && types[st->fn->reg_types[reg]].size == 8))) {
		*off = r->load_off;
		return r->load_root;
	}
	if (kind != TK_PTR) return -1;
	return r->origin >= 0 ? r->origin : (int32_t)reg;
}

int32_t cell_at_value (FnState *st, uint32_t reg)
{
	if (!(reg < st->nn)) return -1;
	int64_t off = 0;
	int32_t root = pointee_root(st, reg, &off);
	int32_t at = -1;

	if (root >= 0) at = find_cell(st, (uint32_t)root, off, 1);
	if (at < 0) at = find_cell(st, reg, 0, 0);
	return at >= 0 ? (int32_t)st->cells[at].ident : -1;
}

void track_param_pointee (FnState *st, int32_t slot, int32_t id)
{
	if (slot < 0 || !st->sum.param_pointee_ids) return;
	if (st->sum.param_pointee_ids[slot] == -1) st->sum.param_pointee_ids[slot] = id;
	else if (st->sum.param_pointee_ids[slot] != id) st->sum.param_pointee_ids[slot] = -2;
}

int param_pointee_lazy (FnState *st, uint32_t root, int64_t off, uint32_t dst, uint32_t k)
{
	int32_t slot = param_slot_of(st, root);


	if (!st->summary || slot < 0 || st->sum.param_pointee_ids[slot] != -1) return 0;
	int32_t id = new_ident(st, IDENT_PARAM, k, root);

	if (id < 0) return 0;
	st->sum.param_pointee_ids[slot] = id;
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 1 });
	if (dst < st->nn) {
		st->regs[dst].prov = id;
		st->regs[dst].load_root = (int32_t)root;
		st->regs[dst].load_off = off;
	}
	touch_ident(st, id, k);
	return 1;
}

void exit_death (FnState *st, RowSpec *r)
{
	RowSpec dth = {
		.id = r->id, .reg = r->reg, .off = r->off, .use_k = r->point,
		.point = 0, .cell = r->cell, .before = 0, .owns = r->owns,
		.space = r->space, .force = r->force
	};
	uint32_t before = st->d->insert_count;

	add_insert(st, &dth);
	if (st->d->insert_count > before && r->id >= 0)
		st->d->idents[r->id].exit_scheduled = 1;
}

