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
	if (reg < st->nn && local_name(st, reg, &(uint16_t){0}))
		st->d->idents[id].home_reg = reg;
	if (reg < st->nn) st->regs[reg].prov = id;
}

static void root_stack_prev_death (FnState *st, uint32_t root, int32_t old, uint32_t k)
{
	if (old < 0 || st->d->idents[old].dropped || st->d->idents[old].escaped
			|| alias_exit_pending(st, old, k) || !st->record)
		return;
	RowSpec dth = (RowSpec){
		.id = old, .reg = root, .off = 0, .use_k = k, .point = k,
		.cell = 0, .before = 1, .owns = 1, .space = 0, .force = 0
	};
	st->d->idents[old].exit_scheduled = 1;
	add_insert(st, &dth);
}

static void sret_track_construct (FnState *st, uint32_t root, int64_t off, int32_t id)
{
	if (!st->summary || root != st->fn->sret || id < 0) return;
	for (uint32_t i = 0; i < st->sum.ret_n; i++)
		if (st->sum.ret_offs[i] == off) ret_track(st, i, id, 0);
}

void root_stack_ident (FnState *st, uint32_t root, uint32_t sym, uint32_t k)
{
	int32_t id = k < st->count ? st->root_site[k] : -1;
	int32_t old = st->root_init[root];

	if (old >= 0 && old != id) {
		root_stack_prev_death(st, root, old, k);
		st->root_gen[root]++;
	}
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
	set_alias_of(st, id, -1);
	p->alias_gen = 0;
	if (sym != NO_SYMBOL) p->destroy_sym = sym;
	st->root_init[root] = id;
	touch_ident(st, id, k);
	sret_track_construct(st, root, 0, id);
}


uint32_t construct_sym (Destroyer *d, TypeId dest, uint32_t sym)
{
	uint32_t off;

	if (sym == NO_SYMBOL || !sym || sym >= d->ir->symtab->count) return sym;
	dest = type_repr(dest);
	if (type_kind(dest) == TK_PTR) dest = type_repr(types[dest].base);
	if (type_kind(dest) != TK_CLASS) return sym;
	if (!type_class_offset(dest, (TypeId)d->ir->symtab->symbols[sym].owner, &off))
		return sym;
	uint32_t dsym = class_sym_of(d, dest);

	return dsym != NO_SYMBOL ? dsym : sym;
}

static int32_t elem_site_ident (FnState *st, uint32_t root, int64_t off, uint32_t k, uint64_t slot)
{
	int32_t id = k < st->count ? st->root_site[k] : -1;

	if (id >= 0) {
		int32_t at = find_cell(st, root, off, 0);

		if (at >= 0 && (int32_t)st->cells[at].ident != id)
			kill_cell(st, root, off, k, 0);
		return id;
	}
	id = slotmap_get(&st->elem_ids, root, (uint32_t)slot);
	if (id >= 0) {
		int32_t at = find_cell(st, root, off, 0);

		if (at >= 0) kill_cell(st, root, off, k, 0);
	}
	id = new_ident(st, IDENT_STACK, k, root);
	if (id >= 0 && k < st->count) st->root_site[k] = id;
	return id;
}

void make_elem_ident (FnState *st, uint32_t root, int64_t off, uint32_t sym, uint32_t k)
{
	TypeId leaf = st->fn->reg_types[root];

	while (type_kind(leaf) == TK_ARRAY) leaf = types[leaf].base;
	if (type_kind(leaf) != TK_CLASS || sym == NO_SYMBOL || sym == 0) return;
	if (!types[leaf].size || off < 0 || off % (int64_t)types[leaf].size != 0) return;
	if (!st->elem_any) return;
	int64_t slot = off / (int64_t)types[leaf].size;
	uint64_t uidx = (uint64_t)root * st->elem_stride + (uint64_t)slot;

	if (uidx >= (uint64_t)st->nn * st->elem_stride) return;
	int32_t id = elem_site_ident(st, root, off, k, (uint64_t)slot);

	if (id < 0) return;
	slotmap_set(st, &st->elem_ids, root, (uint32_t)slot, id);
	put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = 0 });
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->dropped = 0;
	p->exit_scheduled = 0;
	p->escaped = 0;
	p->released = 0;
	p->returned = 0;
	p->unproven = 0;
	p->may_released = 0;
	p->may_null = 0;
	set_alias_of(st, id, -1);
	p->destroy_sym = construct_sym(st->d, leaf, sym);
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
		if (st->field_ids[at] == -1) return -1;
		if (st->field_ids[at] >= 0 && st->field_roots[at] == root
				&& st->field_offs[at] == off)
			return st->field_ids[at];
		at = (at + 1) & (st->field_cap - 1);
	}
	return -1;
}

void field_forget (FnState *st, uint32_t root, int64_t off)
{
	uint32_t at = field_slot(st, root, off);

	if (!st->field_ids) return;
	for (uint32_t n = 0; n < st->field_cap; n++) {
		if (st->field_ids[at] == -1) return;
		if (st->field_ids[at] >= 0 && st->field_roots[at] == root
				&& st->field_offs[at] == off) {
			st->field_ids[at] = -2;
			return;
		}
		at = (at + 1) & (st->field_cap - 1);
	}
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

static int32_t field_site_find (FnState *st, uint32_t k, uint32_t root, int64_t off, uint8_t space)
{
	for (uint32_t i = 0; i < st->field_site_n; i++) {
		FieldSite *s = st->field_site + i;

		if (s->k == k && s->root == root && s->off == off
				&& s->space == space)
			return s->id;
	}
	return -1;
}

static void field_site_set (FnState *st, uint32_t k, uint32_t root, int64_t off, uint8_t space, int32_t id)
{
	for (uint32_t i = 0; i < st->field_site_n; i++) {
		FieldSite *s = st->field_site + i;

		if (s->k == k && s->root == root && s->off == off
				&& s->space == space) {
			s->id = id;
			return;
		}
	}
	if (st->field_site_n >= st->field_site_cap) {
		uint32_t old = st->field_site_cap;
		uint32_t cap = old ? old * 2 : 16;
		FieldSite *fresh = arena_alloc(st->ir->arena, sizeof(FieldSite) * cap);

		if (old) memcpy(fresh, st->field_site, sizeof(FieldSite) * old);
		st->field_site = fresh;
		st->field_site_cap = cap;
	}
	FieldSite *s = st->field_site + st->field_site_n++;

	s->k = k;
	s->root = root;
	s->off = off;
	s->space = space;
	s->id = id;
}

void make_field_ident (FnState *st, CellRef *c, uint32_t sym)
{
	uint32_t root = c->root;
	int64_t off = c->off;
	uint32_t k = c->k;
	uint8_t space = c->space;
	int32_t at = find_cell(st, root, off, space);
	int32_t id = at >= 0 ? (int32_t)st->cells[at].ident
			: field_site_find(st, k, root, off, space);

	if (id < 0) id = field_lookup(st, root, off);
	if (id < 0) {
		id = new_ident(st, IDENT_STACK, k, root);
		if (id < 0) return;
	}
	field_site_set(st, k, root, off, space, id);
	if (at < 0) field_insert(st, root, off, id);
	c->id = id;
	Ident *p = st->d->idents + id;

	p->inited = 1;
	p->destroy_sym = construct_sym(st->d, field_type_at(st, root, off), sym);
	p->dropped = 0;
	if (at < 0) put_cell(st, &(CellRef){ .root = root, .off = off, .id = id, .k = k, .space = space });
	field_link(st, id, root, off, space, field_type_at(st, root, off));
	sret_track_construct(st, root, off, id);
}

static int whole_base_construct (FnState *st, Repr *r, TypeId rt, uint32_t sym)
{
	if (sym == NO_SYMBOL || sym >= st->ir->symtab->count) return 0;
	uint32_t root = (uint32_t)r->alias;

	if (param_slot_of(st, root) >= 0 || st->root_init[root] >= 0) return 0;
	TypeId owner = st->ir->symtab->symbols[sym].owner;
	uint32_t off = 0;

	if (!type_class_offset(rt, owner, &off) || off != (uint32_t)r->alias_off)
		return 0;
	uint32_t dsym = class_sym_of(st->d, rt);

	return dsym != NO_SYMBOL && dsym != sym;
}

static uint32_t whole_construct_sym (FnState *st, Repr *r, TypeId rt, uint32_t sym)
{
	if (whole_base_construct(st, r, rt, sym)) return class_sym_of(st->d, rt);
	return sym;
}

void make_stack_ident (FnState *st, uint32_t reg, uint32_t sym, uint32_t k)
{
	if (!(reg < st->nn)) return;
	Repr *r = st->regs + reg;

	if (r->alias == ALIAS_SRET && st->summary) {
		int32_t id = new_ident(st, IDENT_STACK, k, st->fn->sret);

		if (id >= 0) {
			Ident *p = st->d->idents + id;

			p->inited = 1;
			p->destroy_sym = sym;
			sret_track_construct(st, st->fn->sret, r->alias_off, id);
		}
		return;
	}
	if (r->alias < 0) return;
	uint32_t root = (uint32_t)r->alias;
	TypeId rt = st->fn->reg_types[root];

	if (type_kind(rt) == TK_CLASS) {
		uint32_t rsym = whole_construct_sym(st, r, rt, sym);

		if (r->alias_off == 0) root_stack_ident(st, root, rsym, k);
		else if (rsym != sym) root_stack_ident(st, root, rsym, k);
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
	for (uint32_t r = 0; r < st->nn; r++) {
		if (st->regs[r].prov == id || st->regs[r].derived == id
				|| st->regs[r].gref == id) st->regs[r].dead = 0;
		if (st->root_init && st->root_init[r] == id) st->regs[r].dead = 0;
		if (st->root_ids && st->root_ids[r] == id) st->regs[r].dead = 0;
	}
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

void kill_grown_cells (FnState *st, int32_t root, uint32_t k)
{
	int64_t offs[CELL_CAP];
	uint32_t n = 0;

	if (root >= 0 && (uint32_t)root < st->nn)
		root = (int32_t)slice_canon_root(st, (uint32_t)root);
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

static int release_is_elem (FnState *st, int32_t root, int32_t id)
{
	if (id < 0) return 0;
	root = (int32_t)slice_canon_root(st, (uint32_t)root);
	for (uint32_t i = 0; i < st->ncell; i++) {
		Cell *c = st->cells + i;

		if (c->space == 2 && (int32_t)c->root == root
				&& (int32_t)c->ident == id)
			return 1;
	}
	return 0;
}

void release_elem_cells (FnState *st, Repr *r, uint32_t k)
{
	int32_t root = r->load_root >= 0 ? r->load_root : r->alias;
	int32_t id = r->prov >= 0 ? r->prov : r->derived;

	if (root < 0 || (uint32_t)root >= st->nn) return;
	if (release_is_elem(st, root, id)) return;
	kill_grown_cells(st, root, k);
}

