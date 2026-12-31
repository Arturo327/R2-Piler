#include "sema/common.h"

#include <string.h>

#define ALIGN(v, a) (((v) + (a) - 1) & ~((uint64_t)(a) - 1))

typedef struct {
	uint64_t off;
	uint32_t size;
	uint32_t used;
	uint32_t packed;
} BitUnit;

typedef struct {
	Sema *s;
	StructField *out;
	uint32_t count;
	uint16_t grp;
	uint16_t alt;
	uint16_t groups;
	int record;
	uint64_t base;
	TypeId ft;
	uint64_t fs;
	uint32_t fa;
	uint64_t size;
	uint32_t align;
	uint64_t *off;
	uint32_t *al;
	BitUnit *unit;
	uint16_t *k;
	uint32_t node;
	uint64_t seed_off;
	uint32_t seed_align;
	int uni;
	int packed;
} StructLayout;

static int layout_struct (Sema *s, TypeId id);
static void place (StructLayout *l, uint32_t node);

static int member_is_bitfield (Sema *s, uint32_t idx)
{
	ASTNode *m = s->ast->nodes + idx;

	return m->type == NODE_FIELD_DEC && (m->flags & NODE_FLAG_BITFIELD) != 0;
}

static uint64_t bitfield_slot (BitUnit *u, uint32_t width, uint32_t size, uint64_t off, uint32_t *bit_off)
{
	if (u->size == size && u->used + width <= size * 8u) {
		*bit_off = u->used;
		u->used += width;
		return u->off;
	}

	u->off = u->packed ? off : ALIGN(off, size);
	u->size = size;
	u->used = width;
	*bit_off = 0;
	return u->off;
}

static TypeId int_repr (TypeId id)
{
	for (int i = 0; i < TYPE_MAX; i++) {
		TypeKind kind = type_kind(id);

		if (kind == TK_INT) return id;
		if (kind != TK_ALIAS) return TYPE_ERROR;
		id = types[id].base;
	}
	return TYPE_ERROR;
}

static TypeId holder_for (uint32_t width, int sign)
{
	switch (width <= 8 ? 0 : width <= 16 ? 1 : width <= 32 ? 2 : 3)
	{
	case 0: return sign ? TYPE_i8 : TYPE_u8;
	case 1: return sign ? TYPE_i16 : TYPE_u16;
	case 2: return sign ? TYPE_i32 : TYPE_u32;
	default: return sign ? TYPE_i64 : TYPE_u64;
	}
}

static TypeId bitfield_holder (Sema *s, uint32_t idx)
{
	ASTNode *f = s->ast->nodes + idx;

	if (!(f->flags & NODE_FLAG_BITFIELD_TYPED)) {
		if (f->data_type == TYPE_ERROR) return TYPE_ERROR;
		return holder_for(f->sym, f->data_type == TYPE_UNTYPED_INT);
	}

	if (f->type_node == NO_TYPE_NODE && f->data_type == TYPE_ERROR)
		return TYPE_ERROR;

	TypeId t = int_repr(resolve_type_node(s, f));
	f = s->ast->nodes + idx;
	if (t == TYPE_ERROR)
		error_report(s->err, ERR_ERROR, node_loc(f),
				"bitfield type must be an integer type");
	else if (f->sym > 8u * types[t].size)
		error_report(s->err, ERR_ERROR, node_loc(f),
				"bitfield width %u does not fit in type %s (%u bits)",
				f->sym, type_display_name(t), 8u * types[t].size);
	else {
		f->data_type = t;
		return t;
	}

	f->data_type = TYPE_ERROR;
	return TYPE_ERROR;
}

void sema_decl_struct (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;
	int is_class = n->type == NODE_CLASS_DEC;

	if (!n->str) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				is_class ? "a top-level class needs a name" : "a top-level struct needs a name");
		return;
	}
	if (n->len == 4 && memcmp(n->str, "main", 4) == 0) {
		error_report(s->err, ERR_ERROR, node_loc(n), "'main' must be a function");
		return;
	}
	if (symtab_find(&s->table, n->str, n->len) != NO_SYMBOL) {
		sema_declare(s, idx, SYMBOL_TYPE, TYPE_ERROR);
		return;
	}

	CImportKey *key = sema_cimp_key(s, idx);

	if (key && key->type) {
		sema_declare(s, idx, SYMBOL_TYPE, (TypeId)key->type);
		return;
	}
	TypeId id = add_type(n->str, n->len, is_class ? TK_CLASS : TK_STRUCT, TYPE_VOID);
	if (id == TYPE_ERROR) {
		error_report(s->err, ERR_ERROR, node_loc(n), "too many types");
		return;
	}
	if (key) key->type = id;
	types[id].base = id;
	types[id].decl = idx;
	types[id].is_union = !is_class && (n->flags & NODE_FLAG_UNION) != 0;
	types[id].is_packed = (n->flags & NODE_FLAG_PACKED) != 0;
	sema_declare(s, idx, SYMBOL_TYPE, id);
}

static TypeId field_struct_dep (Sema *s, uint32_t idx)
{
	ASTNode *f = s->ast->nodes + idx;

	if (f->flags & NODE_FLAG_BITFIELD) return TYPE_ERROR;
	if (f->type_node == NO_TYPE_NODE) return TYPE_ERROR;
	ASTNode *ref = f + f->type_node;

	while ((ref->type == NODE_TYPE_ARRAY || ref->type == NODE_TYPE_SLICE
			|| ref->type == NODE_TYPE_CONST)
			&& ref->type_node != NO_TYPE_NODE)
		ref = ref + ref->type_node;

	if (ref->type != NODE_TYPE_REF) return TYPE_ERROR;
	TypeId id = type_unconst_of(type_canon(sema_lookup_type(s, ref->str, ref->len,
			(ref->flags & NODE_FLAG_IMPORT_BODY) != 0)));
	return type_is_struct_like(id) ? id : TYPE_ERROR;
}

static TypeId field_type (Sema *s, uint32_t idx)
{
	ASTNode *f = s->ast->nodes + idx;

	if (f->flags & NODE_FLAG_BITFIELD) return bitfield_holder(s, idx);

	TypeId dep = field_struct_dep(s, idx);
	f = s->ast->nodes + idx;

	if (dep != TYPE_ERROR && types[dep].layout == 1) {
		error_report(s->err, ERR_ERROR, node_loc(f),
				"field '%.*s' has incomplete type '%s';"
				" a struct cannot contain itself, use a pointer",
				(int)f->len, f->str, type_display_name(dep));
		f->type_node = NO_TYPE_NODE;
		f->data_type = TYPE_ERROR;
		return TYPE_ERROR;
	}
	if (dep != TYPE_ERROR) layout_struct(s, dep);

	TypeId t = resolve_type_node(s, s->ast->nodes + idx);
	f = s->ast->nodes + idx;
	if (t == TYPE_ERROR || !types[t].size) return TYPE_ERROR;
	return t;
}

static void add_field (StructLayout *l, uint32_t idx, TypeId type, uint64_t off, uint32_t bit_off)
{
	Sema *s = l->s;
	StructField *out = l->out;
	ASTNode *m = s->ast->nodes + idx;
	StructField *f = out + l->count;

	for (uint32_t i = 0; i < l->count; i++) {
		if (out[i].len != m->len || memcmp(out[i].name, m->str, m->len))
			continue;
		error_report(s->err, ERR_ERROR, node_loc(m),
				"duplicate field '%.*s'", (int)m->len, m->str);
		return;
	}
	f->name = m->str;
	f->len = m->len;
	f->decl = idx;
	f->used = 0;
	f->type = type;
	f->offset = (uint32_t)off;
	f->grp = l->grp;
	f->alt = l->alt;
	f->bits = member_is_bitfield(s, idx) ? (uint8_t)m->sym : 0;
	f->bit_off = (uint8_t)bit_off;
	f->inherited = 0;
	f->hidden = 0;
	l->count++;
}

static void add_inherited_field (StructLayout *l, const StructField *src, uint64_t off)
{
	StructField *f = l->out + l->count;

	*f = *src;
	f->offset += (uint32_t)off;
	f->inherited = 1;
	l->count++;
}

static void add_vptr_field (StructLayout *l, TypeId owner, uint32_t offset)
{
	StructField *f = l->out + l->count;

	f->name = "__r2_vptr";
	f->len = 9;
	f->offset = offset;
	f->decl = types[owner].decl;
	f->type = type_ptr_to(TYPE_VOID);
	f->grp = 0;
	f->alt = 0;
	f->bits = 0;
	f->bit_off = 0;
	f->used = 1;
	f->inherited = 0;
	f->hidden = 1;
	l->count++;
}

static int measure_member (StructLayout *l, uint32_t c)
{
	Sema *s = l->s;
	StructField *out = l->out;
	ASTNode *m = s->ast->nodes + c;

	if (m->type == NODE_FIELD_DEC) {
		l->ft = field_type(s, c);
		if (l->ft == TYPE_ERROR) return 0;
		l->fa = type_align(l->ft);
		l->fs = types[l->ft].size;
		return 1;
	}
	if (m->str) {
		if (l->record) error_report(s->err, ERR_ERROR, node_loc(m),
				"a named struct cannot be declared inside another struct");
		return 0;
	}
	uint16_t grp = l->grp;
	uint16_t alt = l->alt;
	StructLayout sub = { .s = s, .out = out, .grp = grp, .alt = alt };
	place(&sub, c);
	l->ft = TYPE_ERROR;
	l->fs = sub.size;
	l->fa = sub.align;
	return 1;
}

static void place_one (StructLayout *l, uint32_t c)
{
	Sema *s = l->s;
	uint64_t at;
	uint32_t bit_off = 0;

	if (s->ast->nodes[c].type == NODE_FN_DEC) return;
	if (l->record && l->uni) l->alt = ++*l->k;
	if (!measure_member(l, c)) return;
	TypeId ft = l->ft;
	uint64_t fs = l->fs;
	uint32_t fa = l->fa;
	if (member_is_bitfield(s, c) && !l->uni)
		at = bitfield_slot(l->unit, s->ast->nodes[c].sym, (uint32_t)fs,
				*l->off, &bit_off);
	else {
		l->unit->size = 0;
		at = l->uni ? 0 : (l->packed ? *l->off : ALIGN(*l->off, fa));
	}
	if (l->record && ft != TYPE_ERROR)
		add_field(l, c, ft, l->base + at, bit_off);
	else if (l->record) {
		uint64_t saved_base = l->base;
		int saved_record = l->record;

		l->base += at;
		l->record = 1;
		place(l, c);
		fs = l->size;
		fa = l->align;
		l->base = saved_base;
		l->record = saved_record;
	}
	if (at + fs > *l->off) *l->off = at + fs;
	if (fa > *l->al) *l->al = fa;
}

static void place (StructLayout *l, uint32_t node)
{
	Sema *s = l->s;
	int record = l->record;
	uint32_t c = s->ast->nodes[node].child;
	int uni = (s->ast->nodes[node].flags & NODE_FLAG_UNION) != 0;
	int packed = (s->ast->nodes[node].flags & NODE_FLAG_PACKED) != 0;
	uint16_t my_grp = l->grp;
	uint16_t my_alt = l->alt;
	uint16_t k = 0;
	uint64_t off = l->seed_off;
	uint32_t al = l->seed_align ? l->seed_align : 1;
	BitUnit unit = { 0, 0, 0, (uint32_t)packed };
	uint64_t *save_off = l->off;
	uint32_t *save_al = l->al;
	BitUnit *save_unit = l->unit;
	uint16_t *save_k = l->k;
	int save_uni = l->uni;
	int save_packed = l->packed;

	l->off = &off;
	l->al = &al;
	l->unit = &unit;
	l->k = &k;
	l->node = node;
	l->uni = uni;
	l->packed = packed;
	if (uni && record) l->grp = ++l->groups;
	while (c != NO_NODE) {
		place_one(l, c);
		c = s->ast->nodes[c].next_bro;
	}
	l->off = save_off;
	l->al = save_al;
	l->unit = save_unit;
	l->k = save_k;
	l->uni = save_uni;
	l->packed = save_packed;
	l->grp = my_grp;
	l->alt = my_alt;
	l->size = packed ? off : ALIGN(off, al);
	l->align = packed ? 1 : al;
}

static uint32_t count_fields (Sema *s, uint32_t node)
{
	uint32_t c = s->ast->nodes[node].child;
	uint32_t n = 0;

	for (; c != NO_NODE; c = s->ast->nodes[c].next_bro) {
		uint8_t type = s->ast->nodes[c].type;

		if (type == NODE_FIELD_DEC) n++;
		else if (type != NODE_FN_DEC && type != NODE_ERROR)
			n += count_fields(s, c);
	}
	return n;
}

static void check_class_field_names (Sema *s, TypeId id)
{
	uint32_t fields = s->ast->nodes[types[id].decl].child;

	for (; fields != NO_NODE; fields = s->ast->nodes[fields].next_bro) {
		ASTNode *f = s->ast->nodes + fields;

		if (f->type != NODE_FIELD_DEC) continue;
		if ((f->len == 4 && memcmp(f->str, "init", 4) == 0)
				|| (f->len == 7 && memcmp(f->str, "destroy", 7) == 0))
			error_report(s->err, ERR_ERROR, node_loc(f),
					"a class field cannot be named '%.*s'", (int)f->len, f->str);
	}
}

static uint32_t layout_user_fields (const StructLayout *l)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < l->count; i++)
		if (!l->out[i].hidden) n++;
	return n;
}

static void layout_seed_parent (Sema *s, TypeId id, TypeId parent, StructLayout *l)
{
	Type *t = types + id;
	Type *pt = types + parent;
	uint64_t off = 0;
	uint32_t align = 1;

	for (uint16_t i = 0; i < pt->field_count; i++)
		add_inherited_field(l, pt->fields + i, 0);
	if (t->has_vtable && !pt->has_vtable) {
		uint64_t voff = ALIGN(pt->size, 8);

		add_vptr_field(l, id, (uint32_t)voff);
		off = voff + 8;
		align = 8;
	}
	if (off > l->seed_off) l->seed_off = off;
	if (pt->size > l->seed_off) l->seed_off = pt->size;
	if (pt->align > l->seed_align) l->seed_align = pt->align;
	if (align > l->seed_align) l->seed_align = align;
	(void)s;
}

static int layout_struct (Sema *s, TypeId id)
{
	Type *t = types + id;
	int errs = s->err->err_count;
	uint16_t grp = 0;
	uint16_t alt = 0;
	uint16_t groups = 0;

	if (t->layout == 2) return 1;
	if (t->layout != 0) return 0;
	t->layout = 1;
	TypeId parent = t->kind == TK_CLASS ? type_canon(type_unconst_of(t->parent)) : 0;

	if (parent && (parent >= type_count || type_kind(parent) != TK_CLASS))
		parent = 0;
	if (parent && !layout_struct(s, parent)) {
		t->layout = 3;
		return 0;
	}
	uint32_t cap = count_fields(s, t->decl) + (parent ? types[parent].field_count : 0) + 2u;
	StructField *out = arena_alloc(s->arena, sizeof(StructField) * cap);
	if (t->kind == TK_CLASS) check_class_field_names(s, id);
	StructLayout l = {
		.s = s, .out = out,
		.grp = grp, .alt = alt,
		.groups = groups,
		.record = 1
	};
	if (parent) layout_seed_parent(s, id, parent, &l);
	else if (t->has_vtable) {
		add_vptr_field(&l, id, 0);
		l.seed_off = 8;
		l.seed_align = 8;
	}
	place(&l, t->decl);
	uint32_t count = l.count;
	uint64_t size = l.size;
	uint32_t align = l.align;

	if (!layout_user_fields(&l) && s->err->err_count == errs)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + t->decl),
				"%s '%s' must have at least one field",
				t->kind == TK_CLASS ? "class" : "struct", t->name);
	if (size > UINT32_MAX || count > UINT16_MAX)
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + t->decl),
				"%s '%s' is too large",
				t->kind == TK_CLASS ? "class" : "struct", t->name);
	if (s->err->err_count != errs) {
		t->layout = 3;
		return 0;
	}
	bind_struct_type(id, out, (uint16_t)count, (uint32_t)size, align);
	t->layout = 2;
	return 1;
}

static int class_declares_virtual (Sema *s, uint32_t decl)
{
	for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
			m = s->ast->nodes[m].next_bro) {
		ASTNode *fn = s->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && fn->virt) return 1;
	}
	return 0;
}

static void prepare_class_one (Sema *s, uint32_t idx, uint8_t *state)
{
	ASTNode *n = s->ast->nodes + idx;

	if (n->type != NODE_CLASS_DEC || n->sym == NO_SYMBOL) return;
	TypeId id = s->table.symbols[n->sym].type;

	if (id == TYPE_ERROR || id >= type_count) return;
	if (state[id] == 2) return;
	if (state[id] == 1) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"circular inheritance involving class '%s'", type_display_name(id));
		types[id].parent = 0;
		state[id] = 2;
		return;
	}
	state[id] = 1;
	TypeId parent = 0;

	if (n->type_node != NO_TYPE_NODE) {
		TypeId got = resolve_type_node(s, n);

		got = got == TYPE_ERROR ? TYPE_ERROR
				: type_canon(type_unconst_of(got));
		if (got != TYPE_ERROR && got == id)
			error_report(s->err, ERR_ERROR, node_loc(n),
					"class '%s' cannot inherit from itself", type_display_name(id));
		else if (got != TYPE_ERROR && type_kind(got) != TK_CLASS)
			error_report(s->err, ERR_ERROR, node_loc(n),
					"class '%s' can only inherit from a class, not %s",
					type_display_name(id), type_display_name(got));
		else if (got != TYPE_ERROR) parent = got;
	}
	n = s->ast->nodes + idx;
	n->data_type = id;
	types[id].parent = parent;
	if (parent) types[parent].used = 1;
	if (parent) {
		uint32_t pdecl = types[parent].decl;

		if (pdecl < s->ast->count) prepare_class_one(s, pdecl, state);
		parent = types[id].parent;
	}
	types[id].has_vtable = (parent && types[parent].has_vtable)
			|| class_declares_virtual(s, idx);
	state[id] = 2;
}

void sema_prepare_classes (Sema *s)
{
	uint8_t *state = arena_alloc(s->arena, type_count + 1u);

	memset(state, 0, type_count + 1u);
	for (uint32_t idx = s->ast->nodes[0].child; idx != NO_NODE;
			idx = s->ast->nodes[idx].next_bro) {
		if (s->ast->nodes[idx].type != NODE_CLASS_DEC) continue;
		prepare_class_one(s, idx, state);
	}
}

void sema_layout_structs (Sema *s)
{
	uint32_t idx = s->ast->nodes[0].child;

	for (; idx != NO_NODE; idx = s->ast->nodes[idx].next_bro) {
		ASTNode *n = s->ast->nodes + idx;
		TypeId id;

		if ((n->type != NODE_STRUCT_DEC && n->type != NODE_CLASS_DEC)
				|| n->sym == NO_SYMBOL) continue;
		id = s->table.symbols[n->sym].type;
		if (type_is_struct_like(id)) layout_struct(s, id);
	}
}

static void check_field_value (Sema *s, uint32_t item, const StructField *f)
{
	ASTNode *fi = s->ast->nodes + item;
	uint32_t val = fi->child;
	uint8_t vt = s->ast->nodes[val].type;
	TypeKind kind = type_kind(f->type);

	int has_slice = type_dyn_rank(f->type) > 0;
	if ((kind == TK_STRUCT || kind == TK_CLASS) && (vt == NODE_STRUCT_INIT || vt == NODE_ARRAY_INIT)) {
		if (as_struct_init(s, val, f->type)) check_struct_init(s, val, f->type);
	} else if (kind == TK_ARRAY && !has_slice
			&& (vt == NODE_ARRAY_INIT || vt == NODE_LIT_STR)) {
		check_array_init_at(s, f->type, val);
	} else if (vt == NODE_ARRAY_INIT || vt == NODE_STRUCT_INIT
			|| (kind == TK_ARRAY && !has_slice)) {
		error_report(s->err, ERR_ERROR, node_loc(fi),
				"field '%.*s' of type %s cannot be initialized this way",
				(int)fi->len, fi->str, type_display_name(f->type));
	} else {
		TypeId type = check_expr_expect(s, val, f->type);

		if (type == TYPE_ERROR) return;
		if (type != f->type) {
			int ok;
			uint32_t cast = force_cast(s, val, type, f->type, &ok);

			s->ast->nodes[item].child = cast;
			if (!ok) {
				error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + item),
						"cannot initialize field '%.*s' of type %s with a value of type %s;"
						" use an explicit cast with 'as'",
						(int)fi->len, f->name, type_display_name(f->type), type_display_name(type));
				return;
			}
		}
		warn_bitfield_truncation(s, f, s->ast->nodes[item].child);
	}
}

static int union_conflict (const Type *t, const uint8_t *seen, const StructField *f)
{
	for (uint32_t j = 0; f->grp && j < t->field_count; j++) {
		if (seen[j] && t->fields[j].grp == f->grp && t->fields[j].alt != f->alt)
			return 1;
	}
	return 0;
}

static void check_field_init (Sema *s, uint32_t item, TypeId st, uint8_t *seen)
{
	ASTNode *fi = s->ast->nodes + item;
	const StructField *f = find_field(st, fi->str, fi->len);

	if (!f) {
		error_report(s->err, ERR_ERROR, node_loc(fi),
				"%s '%s' has no field '%.*s'",
				type_kind(st) == TK_CLASS ? "class" : "struct",
				type_display_name(st), (int)fi->len, fi->str);
		return;
	}
	if (seen[f - types[st].fields])
		error_report(s->err, ERR_ERROR, node_loc(fi),
				"duplicate field '%.*s' in the initializer", (int)fi->len, fi->str);
	else if (union_conflict(types + st, seen, f))
		error_report(s->err, ERR_ERROR, node_loc(fi),
				"field '%.*s' overlaps another initialized member of the same union",
				(int)fi->len, fi->str);
	seen[f - types[st].fields] = 1;
	check_field_value(s, item, f);
}

int as_struct_init (Sema *s, uint32_t idx, TypeId st)
{
	ASTNode *n = s->ast->nodes + idx;
	TypeId cls = st == TYPE_ERROR ? TYPE_ERROR : type_repr(st);

	if (cls != TYPE_ERROR && type_kind(cls) == TK_CLASS) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"class '%s' cannot be initialized with '{...}'; use '%s(...)'",
				type_display_name(cls), type_display_name(cls));
		return 0;
	}
	if (n->type == NODE_STRUCT_INIT) {
		n->data_type = st;
		return 1;
	}
	if (n->type != NODE_ARRAY_INIT) return 0;
	if (n->child != NO_NODE) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"positional '{...}' initializers are not valid for %s '%s';"
				" use '.field = value'",
				type_kind(st) == TK_CLASS ? "class" : "struct", type_display_name(st));
		return 0;
	}
	n->type = NODE_STRUCT_INIT;
	n->data_type = st;
	return 1;
}

void check_struct_init (Sema *s, uint32_t init_idx, TypeId st)
{
	uint32_t count = types[st].field_count;
	if (!as_struct_init(s, init_idx, st)) return;

	uint8_t *seen = arena_alloc(s->arena, count + 1u);
	uint32_t item = s->ast->nodes[init_idx].child;
	memset(seen, 0, count + 1u);
	while (item != NO_NODE) {
		check_field_init(s, item, st, seen);
		item = s->ast->nodes[item].next_bro;
	}
}
