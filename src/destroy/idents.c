#include "destroy/analysis.h"
void make_heap_ident (FnState *st, uint32_t reg, uint32_t k)
{
	int32_t id = st->heap_at[k];

	if (id < 0) {
		id = new_ident(st, IDENT_HEAP, k, reg);
		if (id < 0) return;
		st->heap_at[k] = id;
	}
	st->d->idents[id].owned = 1;
	if (reg < st->nn) st->regs[reg].prov = id;
}

static void root_stack_prev_death (FnState *st, uint32_t root, int32_t old, uint32_t k)
{
	Death dth;

	if (old < 0 || st->d->idents[old].dropped || st->d->idents[old].escaped
			|| has_live_alias(st, old) || !st->record)
		return;
	dth = (Death){
		.ident = old, .reg = root, .off = 0, .use_k = k, .at = k,
		.cell = 0, .before = 1, .owns = 1, .space = 0, .force = 0
	};
	st->d->idents[old].exit_scheduled = 1;
	add_insert(st, &dth);
}

void root_stack_ident (FnState *st, uint32_t root, uint32_t sym, uint32_t k)
{
	int32_t id = k < st->count ? st->root_site[k] : -1;
	int32_t old = st->root_init[root];

	root_stack_prev_death(st, root, old, k);
	if (old >= 0) st->root_gen[root]++;
	if (sym == 0) sym = NO_SYMBOL;

	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		if (k < st->count) st->root_site[k] = id;
	}
	st->root_ids[root] = id;
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->dropped = 0;
	p->escaped = 0;
	p->released = 0;
	p->returned = 0;
	p->unproven = 0;
	p->may_released = 0;
	p->may_null = 0;
	p->exit_scheduled = 0;
	p->alias_of = -1;
	p->alias_gen = 0;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
	st->root_init[root] = id;
	touch_ident(st, id, k);
}


void make_elem_ident (FnState *st, uint32_t root, int64_t off, uint32_t sym, uint32_t k)
{
	TypeId leaf = st->fn->reg_types[root];

	while (type_kind(leaf) == TK_ARRAY) leaf = types[leaf].base;
	if (type_kind(leaf) != TK_CLASS || sym == NO_SYMBOL || sym == 0) return;
	if (!types[leaf].size || off % (int64_t)types[leaf].size != 0) return;
	if (!st->elem_ids) return;
	uint32_t idx = root * st->elem_stride
			+ (uint32_t)(off / (int64_t)types[leaf].size);
	int32_t id = st->elem_ids[idx];

	if (id >= 0) purge_inserts(st, id);
	else {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		st->elem_ids[idx] = id;
	}
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 0 });
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->dropped = 0;
	p->exit_scheduled = 0;
	p->alias_of = -1;
	p->destroy_sym = sym;
	touch_ident(st, id, k);
	int32_t at = find_cell(st, root, off, 0);

	if (at >= 0) st->cells[at].use_k = k;
}

static uint32_t field_slot (FnState *st, uint32_t root, int64_t off)
{
	uint32_t h = (root * 2654435761u) ^ (uint32_t)(off * 40503u);

	return h & (st->field_cap - 1);
}

static int32_t field_lookup (FnState *st, uint32_t root, int64_t off)
{
	uint32_t at = field_slot(st, root, off);

	for (uint32_t n = 0; n < st->field_cap; n++) {
		if (st->field_ids[at] < 0) return -1;
		if (st->field_roots[at] == root && st->field_offs[at] == off)
			return st->field_ids[at];
		at = (at + 1) & (st->field_cap - 1);
	}
	return -1;
}

static void field_grow (FnState *st)
{
	uint32_t old_cap = st->field_cap;
	int32_t *old_ids = st->field_ids;
	uint32_t *old_roots = st->field_roots;
	int64_t *old_offs = st->field_offs;
	uint32_t new_cap = old_cap ? old_cap * 2 : 64;

	st->field_ids = alloc_minus1(st->ir, new_cap);
	st->field_cap = new_cap;
	st->field_roots = alloc_bytes(st->ir, sizeof(uint32_t) * new_cap);
	st->field_offs = arena_alloc(st->ir->arena, sizeof(int64_t) * new_cap);
	for (uint32_t i = 0; i < old_cap; i++) {
		if (old_ids[i] < 0) continue;
		uint32_t at = field_slot(st, old_roots[i], old_offs[i]);

		while (st->field_ids[at] >= 0)
			at = (at + 1) & (st->field_cap - 1);
		st->field_ids[at] = old_ids[i];
		st->field_roots[at] = old_roots[i];
		st->field_offs[at] = old_offs[i];
	}
}

static void field_insert (FnState *st, uint32_t root, int64_t off, int32_t id)
{
	uint32_t at = field_slot(st, root, off);

	for (uint32_t n = 0; n < st->field_cap && st->field_ids[at] >= 0; n++)
		at = (at + 1) & (st->field_cap - 1);
	if (st->field_ids[at] >= 0) {
		field_grow(st);
		field_insert(st, root, off, id);
		return;
	}
	st->field_ids[at] = id;
	st->field_roots[at] = root;
	st->field_offs[at] = off;
}

void make_field_ident (FnState *st, CellRef *c, uint32_t sym)
{
	uint32_t root = c->root;
	int64_t off = c->off;
	uint32_t k = c->k;
	uint8_t space = c->space;
	int32_t at = find_cell(st, root, off, space);
	int32_t id = at >= 0 ? (int32_t)st->cells[at].ident : field_lookup(st, root, off);

	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
		field_insert(st, root, off, id);
	} else if (at < 0) {
		field_insert(st, root, off, id);
	}
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->destroy_sym = sym;
	p->dropped = 0;
	if (at < 0) put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = space });
}

void make_stack_ident (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->alias < 0) return;
	uint32_t root = (uint32_t)r->alias;
	TypeId rt = st->fn->reg_types[root];

	if (type_kind(rt) == TK_CLASS) {
		if (r->alias_off == 0) root_stack_ident(st, root, sym, k);
		else if (param_slot_of(st, root) < 0 || st->summary)
			make_field_ident(st, &(CellRef){ .root = root, .off = r->alias_off, .k = k }, sym);
	} else if (type_kind(rt) == TK_ARRAY)
		make_elem_ident(st, root, r->alias_off, sym, k);
	else if (type_kind(rt) == TK_STRUCT)
		make_field_ident(st, &(CellRef){ .root = root, .off = r->alias_off, .k = k }, sym);
}

void destroy_mark_dead (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id
				|| st->regs[r].gref == id) st->regs[r].dead = 1;
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((int32_t)st->cells[i].ident == id) st->cells[i].dead = 1;
}

void mark_live (FnState *st, int32_t id)
{
	for (uint32_t r = 0; r < st->nn; r++)
		if (st->regs[r].prov == id || st->regs[r].derived == id
				|| st->regs[r].gref == id) st->regs[r].dead = 0;
	for (uint32_t i = 0; i < st->ncell; i++)
		if ((int32_t)st->cells[i].ident == id) st->cells[i].dead = 0;
}

void purge_inserts (FnState *st, int32_t id)
{
	Destroyer *d = st->d;
	uint32_t j = 0;

	for (uint32_t i = 0; i < d->insert_count; i++)
		if ((int32_t)d->inserts[i].ident != id) d->inserts[j++] = d->inserts[i];
	d->insert_count = j;
	st->row_hash_dirty = 1;
}

void warn_stack_array (FnState *st, Repr *r, IRFn *callee, uint32_t k)
{
	if (!st->record || !callee || r->alias < 0) return;
	if ((uint32_t)r->alias >= st->nn) return;
	TypeId t = st->fn->reg_types[r->alias];
	IRInstr *in = st->ir->instrs + st->start + k;

	if (type_kind(t) != TK_ARRAY || !in->line) return;
	error_report(st->d->sema->err, ERR_WARNING, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
			"passing a stack array to '%.*s', which releases it",
			(int)callee->len, callee->name);
}

void global_diag (FnState *st, int32_t id, uint32_t k)
{
	Ident *p = st->d->idents + id;
	IRInstr *in = st->ir->instrs + st->start + k;

	if ((!st->record && !st->d->skip_record)
			|| (st->d->defer_mode == DESTROY_DEFER_ONLY && !st->d->diag_globals)
			|| p->warned || !in->line) return;
	if (!((p->foreign && p->owned)
			|| (p->pub && p->is_const && (p->owned || p->inited))))
		return;
	p->warned = 1;
	IRGlobal *g = st->ir->globals + p->root;

	error_report(st->d->sema->err, ERR_ERROR, (ErrorLoc){ in->line, in->col ? in->col : 1, 1 },
			"cannot release global '%.*s': its lifetime is managed by the compiler",
			(int)g->len, g->name);
}

void global_by (Ident *p, IRFn *callee)
{
	if (p->by || !callee) return;
	p->by = callee->name;
	p->by_len = callee->len;
}

void release_elem_cells (FnState *st, Repr *r, uint32_t k)
{
	int32_t root = r->load_root >= 0 ? r->load_root : r->alias;
	uint32_t grown = 0;

	if (root < 0 || (uint32_t)root >= st->nn) return;
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;
		Ident *p = st->d->idents + c->ident;

		if (!c->dead && c->space == 2 && (int32_t)c->root == root
				&& p->inited && p->destroy_sym != NO_SYMBOL)
			grown++;
	}
	if (!grown) return;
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

