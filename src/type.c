#include <string.h>

#include "type.h"
#include "arena/arena.h"

Type types[TYPE_MAX];
uint16_t type_count;

#define TYPE_HASH_SIZE (TYPE_MAX * 2)

static uint16_t derived_tab[TYPE_HASH_SIZE];
static uint16_t name_tab[TYPE_HASH_SIZE];
static uint16_t fn_tab[TYPE_HASH_SIZE];
static uint16_t const_tab[TYPE_HASH_SIZE];

static Arena type_arena;
static int type_arena_ready;

static uint16_t *member_tabs[TYPE_MAX];
static uint32_t member_masks[TYPE_MAX];

static int types_frozen = 0;
static TypeId canon_cache[TYPE_MAX];
static TypeId repr_cache[TYPE_MAX];
static TypeId ptr_cache[TYPE_MAX];

static void build_member_tab (TypeId id);

static const Type builtin_types[TYPE_COUNT] = {
	[TYPE_VOID] = { .name = "void", .size = 0, .sign = 0 },
	[TYPE_i8] = { .name = "i8", .size = 1, .sign = 1 },
	[TYPE_u8] = { .name = "u8", .size = 1, .sign = 0 },
	[TYPE_i16] = { .name = "i16", .size = 2, .sign = 1 },
	[TYPE_u16] = { .name = "u16", .size = 2, .sign = 0 },
	[TYPE_i32] = { .name = "i32", .size = 4, .sign = 1 },
	[TYPE_u32] = { .name = "u32", .size = 4, .sign = 0 },
	[TYPE_i64] = { .name = "i64", .size = 8, .sign = 1 },
	[TYPE_u64] = { .name = "u64", .size = 8, .sign = 0 },
	[TYPE_f32] = { .name = "f32", .size = 4, .sign = 0 },
	[TYPE_f64] = { .name = "f64", .size = 8, .sign = 0 },
	[TYPE_UNTYPED_INT] = { .name = "untyped int", .size = 8, .sign = 1 },
	[TYPE_UNTYPED_UINT] = { .name = "untyped uint", .size = 8, .sign = 0 },
	[TYPE_UNTYPED_CHAR] = { .name = "untyped char", .size = 1, .sign = 1 },
	[TYPE_ERROR] = { .name = "error", .size = 0, .sign = 0 },
	[TYPE_NULL] = { .name = "nil", .size = 8, .sign = 0 },
	[TYPE_STR] = { .name = "string", .size = 8, .sign = 0 },
	[TYPE_ANY] = { .name = "any", .size = 16, .sign = 0 }
};

static const uint8_t builtin_kind[TYPE_COUNT] = {
	[TYPE_VOID] = TK_VOID,
	[TYPE_i8] = TK_INT, [TYPE_u8] = TK_INT,
	[TYPE_i16] = TK_INT, [TYPE_u16] = TK_INT,
	[TYPE_i32] = TK_INT, [TYPE_u32] = TK_INT,
	[TYPE_i64] = TK_INT, [TYPE_u64] = TK_INT,
	[TYPE_f32] = TK_FLOAT, [TYPE_f64] = TK_FLOAT,
	[TYPE_UNTYPED_INT] = TK_UNTYPED_INT,
	[TYPE_UNTYPED_UINT] = TK_UNTYPED_INT,
	[TYPE_UNTYPED_CHAR] = TK_UNTYPED_INT,
	[TYPE_ERROR] = TK_ERROR,
	[TYPE_NULL] = TK_NULL,
	[TYPE_STR] = TK_STR,
	[TYPE_ANY] = TK_STRUCT
};

static StructField any_fields[2];

static uint16_t *derived_slot (uint8_t kind, TypeId base, uint32_t count)
{
	uint32_t h = 2166136261u;

	h = (h ^ kind) * 16777619u;
	h = (h ^ base) * 16777619u;
	h = (h ^ count) * 16777619u;
	h ^= h >> 15;
	h &= TYPE_HASH_SIZE - 1;
	while (derived_tab[h]) {
		const Type *t = types + derived_tab[h];

		if (t->kind == kind && t->base == base && t->count == count) break;
		h = (h + 1) & (TYPE_HASH_SIZE - 1);
	}
	return derived_tab + h;
}

static uint16_t *const_slot (TypeId base)
{
	uint32_t h = 2166136261u;

	h = (h ^ 0x636F6E73u) * 16777619u;
	h = (h ^ base) * 16777619u;
	h ^= h >> 15;
	h &= TYPE_HASH_SIZE - 1;
	while (const_tab[h]) {
		if (types[const_tab[h]].plain == base) break;
		h = (h + 1) & (TYPE_HASH_SIZE - 1);
	}
	return const_tab + h;
}

static uint16_t *name_slot (const char *name, uint16_t len)
{
	uint32_t h = 2166136261u;

	for (uint16_t i = 0; i < len; i++)
		h = (h ^ (uint8_t)name[i]) * 16777619u;
	h ^= h >> 15;
	h &= TYPE_HASH_SIZE - 1;
	while (name_tab[h]) {
		const Type *t = types + name_tab[h];

		if (t->len == len && memcmp(t->name, name, len) == 0) break;
		h = (h + 1) & (TYPE_HASH_SIZE - 1);
	}
	return name_tab + h;
}

void init_types (void)
{
	if (type_arena_ready) arena_destroy(&type_arena);
	arena_init(&type_arena);
	type_arena_ready = 1;

	memset(types, 0, sizeof(types));
	memset(derived_tab, 0, sizeof(derived_tab));
	memset(name_tab, 0, sizeof(name_tab));
	memset(fn_tab, 0, sizeof(fn_tab));
	memset(const_tab, 0, sizeof(const_tab));
	memset(member_tabs, 0, sizeof(member_tabs));
	memset(member_masks, 0, sizeof(member_masks));
	memset(canon_cache, 0xFF, sizeof(canon_cache));
	memset(repr_cache, 0xFF, sizeof(repr_cache));
	memset(ptr_cache, 0xFF, sizeof(ptr_cache));
	types_frozen = 0;
	for (int i = 0; i < TYPE_COUNT; i++) {
		types[i] = builtin_types[i];
		types[i].len = (uint16_t)strlen(types[i].name);
		types[i].kind = builtin_kind[i];
		types[i].builtin = 1;
		types[i].base = (TypeId)i;
	}
	type_count = TYPE_COUNT;

	any_fields[0] = (StructField){ .name = "tag", .len = 3,
			.type = type_ptr_to(TYPE_i8), .offset = 0 };
	any_fields[1] = (StructField){ .name = "value", .len = 5,
			.type = TYPE_i64, .offset = 8 };
	types[TYPE_ANY].fields = any_fields;
	types[TYPE_ANY].field_count = 2;
	types[TYPE_ANY].align = 8;
	types[TYPE_ANY].layout = 2;
	build_member_tab(TYPE_ANY);
}

void types_destroy (void)
{
	if (!type_arena_ready) return;

	arena_destroy(&type_arena);
	type_arena_ready = 0;
	type_count = 0;
	memset(types, 0, sizeof(types));
	memset(derived_tab, 0, sizeof(derived_tab));
	memset(name_tab, 0, sizeof(name_tab));
	memset(fn_tab, 0, sizeof(fn_tab));
	memset(const_tab, 0, sizeof(const_tab));
	memset(member_tabs, 0, sizeof(member_tabs));
	memset(member_masks, 0, sizeof(member_masks));
}

static const char *copy_name (const char *name, uint16_t len)
{
	char *copy = arena_alloc(&type_arena, (size_t)len + 1);

	memcpy(copy, name, len);
	copy[len] = '\0';
	return copy;
}

TypeId add_type (const char *name, uint16_t len, TypeKind kind, TypeId base)
{
	if (type_count >= TYPE_MAX || base >= type_count) return TYPE_ERROR;

	TypeId id = type_count++;
	Type *t = types + id;

	t->name = copy_name(name, len);
	t->len = len;
	t->size = types[base].size;
	t->count = 0;
	t->sign = types[base].sign;
	t->kind = (uint8_t)kind;
	t->builtin = 0;
	t->used = 0;
	t->exposed = 0;
	t->is_const = 0;
	t->plain = 0;
	t->base = base;
	t->variant_count = 0;
	t->variants = NULL;
	t->fields = NULL;
	t->field_count = 0;
	t->align = 1;
	t->decl = 0;
	t->layout = 0;
	t->is_union = 0;
	t->is_packed = 0;
	t->has_vtable = 0;
	t->parent = 0;
	t->vtable_count = 0;
	t->params = NULL;
	t->rets = NULL;
	t->param_count = 0;
	t->ret_count = 0;
	t->fn_variadic = 0;

	if (kind == TK_ENUM || kind == TK_ALIAS || kind == TK_NEWTYPE
			|| kind == TK_STRUCT || kind == TK_CLASS) {
		uint16_t *slot = name_slot(name, len);
		*slot = id;
	}
	return id;
}

TypeId type_ptr_to (TypeId base)
{
	if (base == TYPE_ERROR || base >= type_count) return TYPE_ERROR;

	uint16_t *slot = derived_slot(TK_PTR, base, 0);
	if (*slot) return *slot;

	uint32_t total = (uint32_t)types[base].len + 4;
	if (total > UINT16_MAX) return TYPE_ERROR;

	char *name = arena_alloc(&type_arena, (size_t)total + 1);
	memcpy(name, "ptr ", 4);
	memcpy(name + 4, types[base].name, types[base].len);
	name[total] = '\0';

	TypeId id = add_type(name, (uint16_t)total, TK_PTR, base);
	if (id == TYPE_ERROR) return TYPE_ERROR;
	types[id].size = 8;
	types[id].sign = 0;
	*slot = id;
	return id;
}

typedef struct FnSig {
	const TypeId *params;
	uint16_t pc;
	const TypeId *rets;
	uint16_t rc;
	int variadic;
} FnSig;

static uint32_t fn_name_len (const FnSig *sig)
{
	uint64_t total = 4;

	for (uint16_t i = 0; i < sig->pc; i++)
		total += (uint64_t)types[sig->params[i]].len + 2;
	if (sig->variadic) total += 5;
	if (sig->rc == 1) total += (uint64_t)types[sig->rets[0]].len + 3;
	else if (sig->rc > 1) {
		total += 4;
		for (uint16_t i = 0; i < sig->rc; i++)
			total += (uint64_t)types[sig->rets[i]].len + 2;
	}
	return total > UINT16_MAX ? 0 : (uint32_t)total;
}

static char *put_name (char *at, const char *src, uint32_t len)
{
	memcpy(at, src, len);
	return at + len;
}

static char *fn_name (const FnSig *sig, uint16_t *out_len)
{
	uint32_t total = fn_name_len(sig);

	if (!total) return NULL;

	char *name = arena_alloc(&type_arena, (size_t)total + 1);
	char *at = put_name(name, "fn(", 3);

	for (uint16_t i = 0; i < sig->pc; i++) {
		if (i) at = put_name(at, ", ", 2);
		at = put_name(at, types[sig->params[i]].name, types[sig->params[i]].len);
	}
	if (sig->variadic)
		at = put_name(at, sig->pc ? ", ..." : "...", sig->pc ? 5 : 3);
	*at++ = ')';
	if (sig->rc == 1) {
		at = put_name(at, " : ", 3);
		at = put_name(at, types[sig->rets[0]].name, types[sig->rets[0]].len);
	} else if (sig->rc > 1) {
		at = put_name(at, " : (", 4);
		for (uint16_t i = 0; i < sig->rc; i++) {
			if (i) at = put_name(at, ", ", 2);
			at = put_name(at, types[sig->rets[i]].name, types[sig->rets[i]].len);
		}
		*at++ = ')';
	}
	*at = '\0';
	*out_len = (uint16_t)(at - name);
	return name;
}

static int fn_same (const Type *t, const FnSig *sig)
{
	if (t->param_count != sig->pc || t->ret_count != sig->rc
			|| t->fn_variadic != (sig->variadic != 0))
		return 0;
	for (uint16_t i = 0; i < sig->pc; i++)
		if (t->params[i] != sig->params[i]) return 0;
	for (uint16_t i = 0; i < sig->rc; i++)
		if (t->rets[i] != sig->rets[i]) return 0;
	return 1;
}

static uint16_t *fn_slot (const FnSig *sig)
{
	uint32_t h = 2166136261u;

	for (uint16_t i = 0; i < sig->pc; i++)
		h = (h ^ sig->params[i]) * 16777619u;
	h = (h ^ 0xFFFFu) * 16777619u;
	for (uint16_t i = 0; i < sig->rc; i++)
		h = (h ^ sig->rets[i]) * 16777619u;
	h = (h ^ (uint32_t)(sig->variadic != 0)) * 16777619u;
	h ^= h >> 15;
	h &= TYPE_HASH_SIZE - 1;
	while (fn_tab[h] && !fn_same(types + fn_tab[h], sig))
		h = (h + 1) & (TYPE_HASH_SIZE - 1);
	return fn_tab + h;
}

TypeId type_fn_of (const TypeId *params, uint16_t param_count,
		const TypeId *rets, uint16_t ret_count, int variadic)
{
	FnSig sig = { params, param_count, rets, ret_count, variadic };
	uint16_t *slot = fn_slot(&sig);

	if (*slot) return *slot;
	uint16_t len;
	char *name = fn_name(&sig, &len);
	if (!name) return TYPE_ERROR;

	TypeId id = add_type(name, len, TK_FN, TYPE_VOID);
	if (id == TYPE_ERROR) return TYPE_ERROR;

	TypeId *pcopy = arena_alloc(&type_arena, sizeof(TypeId) * (param_count + 1u));
	TypeId *rcopy = arena_alloc(&type_arena, sizeof(TypeId) * (ret_count + 1u));
	for (uint16_t i = 0; i < param_count; i++) pcopy[i] = params[i];
	for (uint16_t i = 0; i < ret_count; i++) rcopy[i] = rets[i];
	pcopy[param_count] = TYPE_VOID;
	rcopy[ret_count] = TYPE_VOID;

	types[id].params = pcopy;
	types[id].rets = rcopy;
	types[id].param_count = param_count;
	types[id].ret_count = ret_count;
	types[id].fn_variadic = variadic != 0;
	types[id].size = 0;
	types[id].sign = 0;
	*slot = id;
	return id;
}

static uint16_t element_name_len (const Type *t)
{
	for (uint16_t i = 0; i < t->len; i++)
		if (t->name[i] == '[') return i;
	return t->len;
}

static uint16_t decimal_len (uint32_t value)
{
	uint16_t len = 1;

	while (value >= 10) {
		value /= 10;
		len++;
	}
	return len;
}

static char *array_name (Type *base, uint32_t count, uint16_t *out_len)
{
	uint16_t leaf = element_name_len(base);
	uint16_t digits = decimal_len(count);
	uint32_t total = (uint32_t)base->len + digits + 2;

	if (total > UINT16_MAX) return NULL;

	char *name = arena_alloc(&type_arena, (size_t)total + 1);
	uint32_t at = 0;

	memcpy(name, base->name, leaf);
	at += leaf;
	name[at++] = '[';
	for (uint16_t i = 0; i < digits; i++)
		name[at + digits - 1 - i] = (char)('0' + count % 10), count /= 10;
	at += digits;
	name[at++] = ']';
	memcpy(name + at, base->name + leaf, base->len - leaf);
	at += base->len - leaf;
	name[at] = '\0';
	*out_len = (uint16_t)at;
	return name;
}

TypeId type_array_of (TypeId base, uint32_t count)
{
	if (base == TYPE_ERROR || base >= type_count) return TYPE_ERROR;
	if (!count || !types[base].size) return TYPE_ERROR;

	uint16_t *slot = derived_slot(TK_ARRAY, base, count);
	if (*slot) return *slot;

	int dyn = type_dyn_rank(base);
	uint64_t total = dyn ? 8u * (1u + (uint64_t)dyn)
		: (uint64_t)types[base].size * count;
	if (total > UINT32_MAX) return TYPE_ERROR;

	uint16_t len;
	char *name = array_name(types + base, count, &len);
	if (!name) return TYPE_ERROR;

	TypeId id = add_type(name, len, TK_ARRAY, base);
	if (id == TYPE_ERROR) return TYPE_ERROR;
	types[id].size = (uint32_t)total;
	types[id].count = count;
	types[id].sign = 0;
	*slot = id;
	return id;
}

TypeId type_slice_of (TypeId base)
{
	if (base == TYPE_ERROR || base >= type_count || !types[base].size)
		return TYPE_ERROR;

	uint16_t *slot = derived_slot(TK_SLICE, base, 0);
	if (*slot) return *slot;

	uint16_t leaf = element_name_len(types + base);
	uint32_t total = (uint32_t)types[base].len + 2;
	if (total > UINT16_MAX) return TYPE_ERROR;

	char *name = arena_alloc(&type_arena, (size_t)total + 1);
	memcpy(name, types[base].name, leaf);
	memcpy(name + leaf, "[]", 2);
	memcpy(name + leaf + 2, types[base].name + leaf, types[base].len - leaf);
	name[total] = '\0';

	TypeId id = add_type(name, (uint16_t)total, TK_SLICE, base);
	if (id == TYPE_ERROR) return TYPE_ERROR;
	types[id].size = 8u * (uint32_t)(2 + type_dyn_rank(base));
	types[id].count = 0;
	types[id].sign = 0;
	*slot = id;
	return id;
}

TypeId type_const_of (TypeId base)
{
	if (base == TYPE_ERROR || base >= type_count) return TYPE_ERROR;
	if (types[base].is_const) return base;

	if (type_kind(base) == TK_ARRAY || type_kind(base) == TK_SLICE) {
		TypeId elem = type_const_of(types[base].base);

		if (elem == TYPE_ERROR) return TYPE_ERROR;
		return type_kind(base) == TK_ARRAY
				? type_array_of(elem, types[base].count) : type_slice_of(elem);
	}

	uint16_t *slot = const_slot(base);
	if (*slot) return *slot;
	if (type_count >= TYPE_MAX) return TYPE_ERROR;

	uint32_t total = (uint32_t)types[base].len + 6;
	if (total > UINT16_MAX) return TYPE_ERROR;

	char *name = arena_alloc(&type_arena, (size_t)total + 1);
	memcpy(name, "const ", 6);
	memcpy(name + 6, types[base].name, types[base].len);
	name[total] = '\0';

	TypeId id = type_count++;
	types[id] = types[base];
	types[id].name = name;
	types[id].len = (uint16_t)total;
	types[id].is_const = 1;
	types[id].plain = base;
	types[id].builtin = 0;
	types[base].used = 1;
	member_tabs[id] = member_tabs[base];
	member_masks[id] = member_masks[base];
	*slot = id;
	return id;
}

TypeId type_unconst_of (TypeId id)
{
	if (id >= type_count || !types[id].is_const) return id;
	return types[id].plain;
}

int type_is_const (TypeId id)
{
	return id < type_count && types[id].is_const;
}

void types_refresh_const (void)
{
	for (TypeId id = TYPE_COUNT; id < type_count; id++) {
		TypeId p = types[id].plain;

		if (!types[id].is_const || p >= type_count) continue;
		types[id].size = types[p].size;
		types[id].count = types[p].count;
		types[id].sign = types[p].sign;
		types[id].base = types[p].base;
		types[id].align = types[p].align;
		types[id].decl = types[p].decl;
		types[id].fields = types[p].fields;
		types[id].field_count = types[p].field_count;
		types[id].layout = types[p].layout;
		types[id].is_union = types[p].is_union;
		types[id].is_packed = types[p].is_packed;
		types[id].has_vtable = types[p].has_vtable;
		types[id].parent = types[p].parent;
		types[id].vtable_count = types[p].vtable_count;
		types[id].variants = types[p].variants;
		types[id].variant_count = types[p].variant_count;
		member_tabs[id] = member_tabs[p];
		member_masks[id] = member_masks[p];
	}
}

TypeId type_flat_element (TypeId id)
{
	for (int i = 0; i < TYPE_MAX; i++) {
		TypeKind kind = type_kind(id);

		if (kind != TK_ARRAY && kind != TK_SLICE) return id;
		id = types[id].base;
	}
	return TYPE_ERROR;
}

int type_array_rank (TypeId id)
{
	int rank = 0;

	while (type_kind(id) == TK_ARRAY) {
		rank++;
		id = types[id].base;
	}
	return rank;
}

int type_slice_rank (TypeId id)
{
	int rank = 0;

	while (type_kind(id) == TK_SLICE) {
		rank++;
		id = types[id].base;
	}
	return rank;
}

int type_dyn_rank (TypeId id)
{
	int rank = 0;

	while (type_kind(id) == TK_ARRAY || type_kind(id) == TK_SLICE) {
		if (type_kind(id) == TK_SLICE) rank++;
		id = types[id].base;
	}
	return rank;
}

int type_is_mixed (TypeId id)
{
	int arrays = 0;
	int slices = 0;

	while (type_kind(id) == TK_ARRAY || type_kind(id) == TK_SLICE) {
		if (type_kind(id) == TK_SLICE) slices = 1;
		else arrays = 1;
		id = types[id].base;
	}
	return arrays && slices;
}

int type_is_aggregate (TypeId id)
{
	TypeKind kind = type_kind(id);

	return kind == TK_ARRAY || kind == TK_SLICE || type_is_struct_like(id);
}

int type_scalar_leaves (TypeId id, int *budget)
{
	const Type *t = types + id;

	if (t->kind != TK_STRUCT && t->kind != TK_CLASS) {
		(*budget)--;
		return !type_is_aggregate(id) && *budget >= 0;
	}
	if (t->is_union) return 0;
	for (uint16_t i = 0; i < t->field_count; i++) {
		if (!type_scalar_leaves(t->fields[i].type, budget)) return 0;
	}
	return 1;
}

uint32_t type_align (TypeId id)
{
	int has_slice = 0;
	TypeId cur = id;

	while (type_kind(cur) == TK_ARRAY || type_kind(cur) == TK_SLICE) {
		if (type_kind(cur) == TK_SLICE) has_slice = 1;
		cur = types[cur].base;
	}

	if (cur == TYPE_ERROR) return 8;
	if (types[cur].kind == TK_STRUCT || types[cur].kind == TK_CLASS) {
		uint32_t a = types[cur].align;
		if (has_slice && a < 8) a = 8;
		return a;
	}
	uint32_t size = types[cur].size;
	uint32_t a = size > 8 ? 8 : (size ? size : 1);
	if (has_slice && a < 8) a = 8;
	return a;
}

TypeId find_type (const char *name, uint16_t len)
{
	uint16_t *slot = name_slot(name, len);

	if (*slot) {
		const Type *t = types + *slot;

		if (t->len == len && memcmp(t->name, name, len) == 0) {
			types[*slot].used = 1;
			return *slot;
		}
	}
	return TYPE_ERROR;
}

static uint32_t member_hash (const char *name, uint16_t len)
{
	uint32_t h = 2166136261u;

	for (uint16_t i = 0; i < len; i++)
		h = (h ^ (uint8_t)name[i]) * 16777619u;
	h ^= h >> 15;
	return h;
}

static void build_member_tab (TypeId id)
{
	uint32_t count = type_is_struct_like(id) ? types[id].field_count
		: types[id].variant_count;
	uint32_t size = 4;

	while (size < count * 2u) size <<= 1;
	uint16_t *tab = arena_alloc(&type_arena, (size_t)size * sizeof(uint16_t));

	memset(tab, 0, (size_t)size * sizeof(uint16_t));
	for (uint32_t i = 0; i < count; i++) {
		const char *name = type_is_struct_like(id)
			? types[id].fields[i].name : types[id].variants[i].name;
		uint16_t len = type_is_struct_like(id)
			? types[id].fields[i].len : types[id].variants[i].len;
		uint32_t at = member_hash(name, len) & (size - 1);

		while (tab[at]) at = (at + 1) & (size - 1);
		tab[at] = (uint16_t)(i + 1);
	}
	member_tabs[id] = tab;
	member_masks[id] = size - 1;
}

static uint16_t member_find (TypeId id, const char *name, uint16_t len)
{
	uint16_t *tab = member_tabs[id];
	uint32_t mask = member_masks[id];
	uint32_t at = member_hash(name, len) & mask;

	while (tab[at]) {
		uint16_t idx = (uint16_t)(tab[at] - 1);
		int struct_like = type_is_struct_like(id);
		const char *candidate = struct_like ? types[id].fields[idx].name
			: types[id].variants[idx].name;
		uint16_t clen = struct_like ? types[id].fields[idx].len
			: types[id].variants[idx].len;

		if (clen == len && memcmp(candidate, name, len) == 0)
			return (uint16_t)(idx + 1);
		at = (at + 1) & mask;
	}
	return 0;
}

int bind_enum_type (TypeId id, const EnumVariant *vars, uint16_t count)
{
	if (id < TYPE_COUNT || id >= type_count) return 0;

	EnumVariant *copy = arena_alloc(&type_arena, sizeof(EnumVariant) * count);
	for (uint16_t i = 0; i < count; i++) {
		copy[i].name = copy_name(vars[i].name, vars[i].len);
		copy[i].value = vars[i].value;
		copy[i].decl = vars[i].decl;
		copy[i].len = vars[i].len;
		copy[i].used = vars[i].used;
	}

	types[id].variants = copy;
	types[id].variant_count = count;
	build_member_tab(id);
	return 1;
}

EnumVariant *find_variant (TypeId id, const char *name, uint16_t len)
{
	if (id >= type_count || type_kind(id) != TK_ENUM) return NULL;

	uint16_t hit = member_tabs[id] ? member_find(id, name, len) : 0;

	if (!hit) {
		for (uint16_t i = 0; i < types[id].variant_count; i++) {
			EnumVariant *v = types[id].variants + i;
			if (v->len == len && memcmp(v->name, name, len) == 0) {
				hit = (uint16_t)(i + 1);
				break;
			}
		}
	}
	if (!hit) return NULL;
	EnumVariant *v = types[id].variants + hit - 1;

	v->used = 1;
	types[id].used = 1;
	return v;
}

int bind_struct_type (TypeId id, const StructField *fields, uint16_t count, uint32_t size, uint32_t align)
{
	if (id < TYPE_COUNT || id >= type_count) return 0;

	StructField *copy = arena_alloc(&type_arena, sizeof(StructField) * (count + 1u));
	for (uint16_t i = 0; i < count; i++) {
		copy[i] = fields[i];
		copy[i].name = copy_name(fields[i].name, fields[i].len);
	}

	types[id].fields = copy;
	types[id].field_count = count;
	types[id].size = size;
	types[id].align = align;
	build_member_tab(id);
	return 1;
}

static void mark_inherited_field_used (TypeId id, StructField *f)
{
	TypeId cur = id;

	for (int depth = 0; depth < type_count; depth++) {
		if (cur >= type_count || type_kind(cur) != TK_CLASS) return;
		TypeId parent = type_canon(type_unconst_of(types[cur].parent));

		if (parent == 0 || parent >= type_count || type_kind(parent) != TK_CLASS)
			return;
		Type *pt = types + parent;

		for (uint16_t i = 0; i < pt->field_count; i++)
			if (pt->fields[i].decl == f->decl) pt->fields[i].used = 1;
		pt->used = 1;
		cur = parent;
	}
}

StructField *find_field (TypeId id, const char *name, uint16_t len)
{
	if (id >= type_count || !type_is_struct_like(id)) return NULL;

	uint16_t hit = member_tabs[id] ? member_find(id, name, len) : 0;

	if (!hit) {
		for (uint16_t i = 0; i < types[id].field_count; i++) {
			StructField *f = types[id].fields + i;
			if (f->len == len && memcmp(f->name, name, len) == 0) {
				hit = (uint16_t)(i + 1);
				break;
			}
		}
	}
	if (!hit) return NULL;
	StructField *f = types[id].fields + hit - 1;

	f->used = 1;
	types[id].used = 1;
	if (f->inherited) mark_inherited_field_used(id, f);
	return f;
}

TypeKind type_kind (TypeId id)
{
	if (id >= type_count) return TK_INVALID;
	return (TypeKind)types[id].kind;
}

int type_is_nominal (TypeId id)
{
	TypeKind kind = type_kind(id);

	return kind == TK_ENUM || kind == TK_NEWTYPE;
}

int type_is_struct_like (TypeId id)
{
	TypeKind kind = type_kind(id);

	return kind == TK_STRUCT || kind == TK_CLASS;
}

int type_is_float (TypeId id)
{
	return type_kind(type_repr(id)) == TK_FLOAT;
}

void types_freeze (void)
{
	types_frozen = 1;
}

TypeId type_canon (TypeId id)
{
	TypeId hit = types_frozen && id < TYPE_MAX ? canon_cache[id] : UINT16_MAX;

	if (hit != UINT16_MAX) return hit;
	TypeId result;

	if (type_kind(id) != TK_ALIAS) result = id;
	else if (type_is_const(id)) result = type_const_of(types[id].base);
	else result = types[id].base;
	if (types_frozen && id < TYPE_MAX) canon_cache[id] = result;
	return result;
}

TypeId type_repr (TypeId id)
{
	TypeId key = id;
	TypeId hit = types_frozen && id < TYPE_MAX ? repr_cache[id] : UINT16_MAX;

	if (hit != UINT16_MAX) return hit;
	int is_const = 0;
	TypeId result = TYPE_ERROR;

	for (int i = 0; i < TYPE_MAX; i++) {
		TypeKind kind = type_kind(id);

		if (type_is_const(id)) is_const = 1;
		if (kind != TK_ALIAS && kind != TK_NEWTYPE) {
			result = is_const ? type_const_of(id) : id;
			break;
		}
		id = types[id].base;
	}
	if (types_frozen && key < TYPE_MAX) repr_cache[key] = result;
	return result;
}

TypeId type_ptr_repr (TypeId id)
{
	TypeId hit = types_frozen && id < TYPE_MAX ? ptr_cache[id] : UINT16_MAX;

	if (hit != UINT16_MAX) return hit;
	TypeId repr = type_repr(id);
	TypeId result = type_kind(repr) == TK_PTR ? repr : TYPE_ERROR;

	if (types_frozen && id < TYPE_MAX) ptr_cache[id] = result;
	return result;
}

uint32_t type_vptr_offset (TypeId cls)
{
	cls = type_canon(type_unconst_of(cls));
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	for (uint16_t i = 0; i < types[cls].field_count; i++)
		if (types[cls].fields[i].hidden && types[cls].fields[i].len == 9)
			return types[cls].fields[i].offset;
	return 0;
}

int type_class_offset (TypeId derived, TypeId base, uint32_t *off)
{
	TypeId cur = type_canon(type_unconst_of(derived));
	TypeId want = type_canon(type_unconst_of(base));
	uint32_t total = 0;

	for (int i = 0; i < TYPE_MAX; i++) {
		if (cur == want) {
			*off = total;
			return 1;
		}
		if (type_kind(cur) != TK_CLASS || cur >= type_count) return 0;
		TypeId parent = type_canon(type_unconst_of(types[cur].parent));

		if (parent == cur || parent >= type_count
				|| type_kind(parent) != TK_CLASS) return 0;
		cur = parent;
	}
	return 0;
}
