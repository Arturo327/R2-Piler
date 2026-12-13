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
	if (a->gref != b->gref) return 0;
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

int32_t new_ident (FnState *st, uint8_t kind, uint32_t k, uint32_t root)
{
	Destroyer *d = st->d;

	if (d->ident_count >= d->ident_cap) return -1;
	int32_t id = (int32_t)d->ident_count++;
	Ident *p = d->idents + id;

	memset(p, 0, sizeof(*p));
	p->alias_of = -1;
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

void touch_root (FnState *st, uint32_t root, uint32_t k)
{
	int32_t id = st->root_init[root];

	if (id >= 0) touch_ident(st, id, k);
	st->use_k[root] = k;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 0 && st->cells[i].root == root)
			st->cells[i].use_k = k;
}

void escape_root (FnState *st, uint32_t root)
{
	if (st->root_init[root] >= 0) st->d->idents[st->root_init[root]].escaped = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].root == root) st->d->idents[st->cells[i].ident].escaped = 1;
}

void escape_ident (Destroyer *d, int32_t id, uint8_t why)
{
	Ident *p;

	if (id < 0) return;
	p = d->idents + id;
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

	for (uint32_t i = 0; i < st->ncell; i++)
		if (st->cells[i].space == 1
				&& ((int32_t)st->cells[i].root == oroot || (int32_t)st->cells[i].root == r->load_root))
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

const char *local_name (Destroyer *d, uint32_t reg, uint16_t *len)
{
	SymbolTable *t = &d->sema->table;

	for (uint32_t i = 0; i < t->count; i++) {
		Symbol *s = t->symbols + i;

		if (s->kind == SYMBOL_VAR && s->depth && s->ir_id == reg && s->name) {
			*len = s->len;
			return s->name;
		}
	}
	return NULL;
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
			const char *name = local_name(st->d, r, len);

			if (name) return name;
		}
	return NULL;
}

int is_cell_root (FnState *st, uint32_t root)
{
	TypeId t = st->fn->reg_types[root];

	if (type_kind(t) == TK_SLICE) return 1;
	return type_kind(t) == TK_ARRAY && types[t].base == TYPE_u64;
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

void add_row (FnState *st, RowSpec *r)
{
	Destroyer *d = st->d;

	if (d->insert_count >= d->insert_cap
			|| (d->idents[r->id].kind == IDENT_PARAM && !d->idents[r->id].owned)) return;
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
	ins->defer = NO_DEFER;
}

static int defer_row_exists (FnState *st, uint32_t idx, int32_t id, uint32_t point, uint8_t before)
{
	Destroyer *d = st->d;

	for (uint32_t i = st->insert_mark; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;

		if (in->fn == st->fidx && in->defer == idx && (int32_t)in->ident == id
				&& in->point == point && in->before == before)
			return 1;
	}
	return 0;
}

int has_live_alias (FnState *st, int32_t id)
{
	Destroyer *d = st->d;

	for (uint32_t j = st->ident_mark; j < d->ident_count; j++) {
		Ident *c = d->idents + j;

		if (c->fn == st->fidx && c->alias_of == id && !c->dropped && !c->exit_scheduled)
			return 1;
	}
	return 0;
}

int add_defer_rows (FnState *st, RowSpec *r)
{
	Destroyer *d = st->d;
	int32_t id = r->id;
	uint8_t cell = r->cell;
	uint32_t point = r->point;
	uint8_t before = r->before;
	uint8_t edge = r->edge;
	Ident *p = d->idents + id;
	int32_t aid = id;


	if (p->escaped || p->released) return 0;
	while (d->idents[aid].alias_of >= 0 && aid != d->idents[aid].alias_of)
		aid = d->idents[aid].alias_of;
	uint32_t bc = d->insert_count;
	int releases = 0;
	int escapes = 0;
	int added = 0;

	for (uint32_t s = 0; s < st->defer_n; s++) {
		uint32_t idx = st->defer_list[s];
		IRDefer *df = st->ir->defers + idx;

		if (!df->smart) continue;
		if (st->snap_ident[s] != id && st->snap_ident[s] != aid) continue;
		if (aid == id && st->snap_ident[s] == id && has_live_alias(st, id)) continue;
		if (aid != id) {
			if (st->snap_gen[s] != p->alias_gen) continue;
		} else if (df->var_reg < st->nn && st->snap_gen[s] != st->root_gen[df->var_reg])
			continue;
		if (cell && type_kind(type_repr(df->var_type)) == TK_CLASS) continue;
		if (defer_row_exists(st, idx, id, point, before)) continue;
		add_row(st, r);
		if (d->insert_count == bc) continue;
		d->inserts[d->insert_count - 1].defer = idx;
		d->inserts[d->insert_count - 1].edge = edge;
		df->fired = 1;
		if (df->body_releases) releases = 1;
		if (df->body_escapes) escapes = 1;
		added++;
		bc = d->insert_count;
	}
	if (releases) p->released = 1;
	return (releases || escapes) ? 2 : added;
}

void add_insert (FnState *st, Death *dth)
{
	if (!st->record || dth->ident < 0) return;
	if (!dth->force && st->d->idents[dth->ident].in_container) return;
	if (!dth->owns) {
		st->d->idents[dth->ident].escaped = 1;
		return;
	}
	uint32_t point = dth->at;
	uint8_t before = dth->before;

	if (!before) {
		death_point(st, dth->use_k, &point, &before);
	} else {
		while (point > st->bstart
				&& st->ir->instrs[st->start + point - 1].op == IR_ARG) point--;
	}
	uint32_t bc = st->d->insert_count;
	RowSpec rs = { .id = dth->ident, .reg = dth->reg, .cell = dth->cell,
			.off = dth->off, .point = point, .before = before, .space = dth->space };
	int fired = add_defer_rows(st, &rs);

	if (st->d->insert_count > bc) st->d->idents[dth->ident].unproven = 0;
	if (fired == 2 || st->d->defer_mode == DESTROY_DEFER_ONLY) return;
	if (has_live_alias(st, dth->ident)) return;
	add_row(st, &rs);
	if (st->d->insert_count > bc && !st->d->idents[dth->ident].escaped)
		st->d->idents[dth->ident].unproven = 0;
	if (dth->force && st->d->insert_count > bc)
		st->d->inserts[st->d->insert_count - 1].edge = 1;
}

void kill_reg (FnState *st, uint32_t reg, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;
	Death dth = {
		.ident = r->dead ? -1 : (r->prov >= 0 ? r->prov : r->derived),
		.reg = reg, .off = 0, .use_k = k, .at = k,
		.cell = 0, .before = 1, .owns = r->prov >= 0
	};

	repr_clear(r);
	st->use_k[reg] = k;
	for (uint32_t i = st->ncell; i-- > 0;)
		if (st->cells[i].space == 1 && st->cells[i].root == reg) {
			st->ncell--;
			st->cells[i] = st->cells[st->ncell];
		}
	if (dth.ident >= 0 && !has_holder(st, dth.ident)) {
		if (dth.owns) st->d->idents[dth.ident].exit_scheduled = 1;
		add_insert(st, &dth);
	}
}


void kill_cell (FnState *st, uint32_t root, int64_t off, uint32_t k, uint8_t space)
{
	int32_t at = find_cell(st, root, off, space);

	if (at < 0) return;
	Death dth = {
		.ident = (int32_t)st->cells[at].ident, .reg = root,
		.off = st->cells[at].off, .use_k = k, .at = k,
		.cell = 1, .before = 1, .owns = 1, .space = space
	};

	st->ncell--;
	st->cells[at] = st->cells[st->ncell];
	int held = space == 0 ? has_other_holder(st, dth.ident, root)
			: has_holder(st, dth.ident);

	if (!held || types[st->fn->reg_types[root]].size > 8) {
		st->d->idents[dth.ident].exit_scheduled = 1;
		add_insert(st, &dth);
		destroy_mark_dead(st, dth.ident);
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
	for (uint32_t i = 0; i < st->frec_n; i++)
		if (st->frec_kind[i] == kind && st->frec_slot[i] == slot
				&& st->frec_off[i] == off)
			return;
	if (st->frec_n >= FIELD_REC_CAP) return;
	uint32_t i = st->frec_n++;

	st->frec_kind[i] = kind;
	st->frec_slot[i] = slot;
	st->frec_off[i] = off;
	st->frec_type[i] = type;
	st->frec_release[i] = release;
	st->frec_destroy[i] = destroy;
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
	TypeId ft;
	Ident *p;

	if (slot < 0 || id < 0) return;
	ft = field_type_at(st, root, off);
	if (ft == TYPE_ERROR) return;
	p = st->d->idents + id;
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
		for (int32_t i = (int32_t)k - 1; i >= 0; i--) {
			IRInstr *cand = st->ir->instrs + st->start + i;

			if (cand->dst == cur) {
				d = cand;
				break;
			}
		}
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

void record_release (FnState *st, uint32_t reg, uint32_t k)
{
	int64_t off = 0;
	int32_t root;
	int32_t slot;
	TypeId ft;

	if (!st->summary || !(reg < st->nn)) return;
	root = release_root_of(st, reg, k, &off);
	if (root < 0 || (uint32_t)root >= st->nn) return;
	slot = param_slot_of(st, (uint32_t)root);
	if (slot < 0) return;
	ft = field_type_at(st, (uint32_t)root, off);
	if (ft == TYPE_ERROR) ft = st->fn->reg_types[reg];
	FieldRecSpec rs = { .kind = FREC_RELEASE, .slot = (uint32_t)slot,
			.off = off, .type = ft };

	field_rec_add(st, &rs);
}

int destroy_releases_field (FnState *st, TypeId root_type, int64_t off)
{
	TypeId cls = type_canon(root_type);
	uint32_t sym;

	if (type_kind(cls) == TK_PTR) cls = type_canon(types[cls].base);
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	sym = class_destroy_sym(st->d, cls);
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
	if (type_kind(st->fn->reg_types[reg]) != TK_PTR) return -1;
	Repr *r = st->regs + reg;

	if (r->load_root >= 0 && (uint32_t)r->load_root < st->nn) {
		*off = r->load_off;
		return r->load_root;
	}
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
	if (slot < 0 || !st->param_pointee_ids) return;
	if (st->param_pointee_ids[slot] == -1) st->param_pointee_ids[slot] = id;
	else if (st->param_pointee_ids[slot] != id) st->param_pointee_ids[slot] = -2;
}

int param_pointee_lazy (FnState *st, uint32_t root, int64_t off, uint32_t dst, uint32_t k)
{
	int32_t slot = param_slot_of(st, root);

	if (!st->summary || slot < 0 || st->param_pointee_ids[slot] != -1) return 0;
	int32_t id = new_ident(st, IDENT_PARAM, k, root);

	if (id < 0) return 0;
	st->param_pointee_ids[slot] = id;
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
	Death dth = {
		.ident = r->id, .reg = r->reg, .off = r->off, .use_k = r->point,
		.at = 0, .cell = r->cell, .before = 0, .owns = r->owns,
		.space = r->space, .force = r->force
	};

	add_insert(st, &dth);
}

