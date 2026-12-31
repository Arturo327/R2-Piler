#include "sema/common.h"

#include <stdio.h>
#include <string.h>

static double float_bits (uint64_t bits)
{
	double value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

static int is_inf_double (double value)
{
	uint64_t bits;

	memcpy(&bits, &value, sizeof(bits));
	return (bits & 0x7fffffffffffffffull) == 0x7ff0000000000000ull;
}

static void make_float_lit (ASTNode *n, double value, TypeId t)
{
	n->type = NODE_LIT_FLOAT;
	memcpy(&n->u64, &value, sizeof(value));
	n->data_type = t;
	n->child = NO_NODE;
}

int sema_any_packable (TypeId type)
{
	TypeKind kind = type_kind(type);

	if (kind == TK_NULL || kind == TK_STR || kind == TK_PTR) return 1;
	if (kind == TK_UNTYPED_INT || kind == TK_FLOAT) return 1;
	if (kind != TK_INT && kind != TK_ENUM && kind != TK_NEWTYPE) return 0;
	uint32_t size = types[type].size;

	return size == 1 || size == 2 || size == 4 || size == 8;
}

int sema_const_compat (TypeId from, TypeId to)
{
	if (type_unconst_of(from) != type_unconst_of(to)) return 0;
	return !(type_is_const(from) && !type_is_const(to));
}

static int decay_to_ptr_ok (TypeId elem, TypeId to)
{
	TypeId base = types[to].base;

	if (type_unconst_of(base) == TYPE_VOID) return !type_is_const(elem);
	return sema_const_compat(elem, base);
}

static int class_ptr_upcast (TypeId from, TypeId to)
{
	if (type_kind(from) != TK_PTR || type_kind(to) != TK_PTR) return 0;
	TypeId fb = type_unconst_of(types[from].base);
	TypeId tb = type_unconst_of(types[to].base);
	TypeId fc = type_canon(fb);
	TypeId tc = type_canon(tb);

	if (type_kind(fc) != TK_CLASS || type_kind(tc) != TK_CLASS) return 0;
	if (type_is_const(types[from].base) && !type_is_const(types[to].base))
		return 0;
	uint32_t off;
	return type_class_offset(fc, tc, &off);
}

static int ptr_cast_ok (TypeId from, TypeId to)
{
	TypeId fb = types[from].base;
	TypeId tb = types[to].base;

	if (fb == tb) return 1;
	if (type_unconst_of(fb) == TYPE_VOID || type_unconst_of(tb) == TYPE_VOID)
		return type_is_const(tb) || !type_is_const(fb);
	return sema_const_compat(fb, tb);
}

int sema_implicit_cast_ok (TypeId from, TypeId to)
{
	if (from == to) return 1;
	if (from == TYPE_ERROR || to == TYPE_ERROR) return 0;
	if (from == TYPE_VOID || to == TYPE_VOID) return 0;
	if (to == TYPE_ANY) return sema_any_packable(from);

	from = type_unconst_of(from);
	to = type_unconst_of(to);
	if (from == to) return 1;

	TypeKind from_kind = type_kind(from);
	TypeKind to_kind = type_kind(to);

	if (type_is_float(from) || type_is_float(to)) {
		if (!type_is_float(from) || !type_is_float(to)) return 0;
		return types[type_repr(to)].size >= types[type_repr(from)].size;
	}
	if (from == TYPE_NULL) return type_ptr_repr(to) != TYPE_ERROR;
	if (to == TYPE_NULL) return 0;
	if (from == TYPE_STR)
		return (to_kind == TK_PTR && type_unconst_of(types[to].base) == TYPE_i8)
				|| (to_kind == TK_SLICE && type_unconst_of(types[to].base) == TYPE_i8);
	if (to == TYPE_STR) return 0;
	if (from_kind == TK_ARRAY && type_dyn_rank(to) > 0)
		return sema_const_compat(type_flat_element(from), type_flat_element(to))
				&& sema_dims_match(from, to);
	if (from_kind == TK_ARRAY || from_kind == TK_SLICE)
		return to_kind == TK_PTR && decay_to_ptr_ok(type_flat_element(from), to);
	if (type_dyn_rank(from) > 0 && type_dyn_rank(to) > 0)
		return sema_const_compat(type_flat_element(from), type_flat_element(to))
				&& sema_dims_match(from, to);
	if (to_kind == TK_ARRAY) return 0;
	if (to_kind == TK_SLICE) return 0;
	if (from_kind == TK_STRUCT || from_kind == TK_CLASS
			|| to_kind == TK_STRUCT || to_kind == TK_CLASS) return 0;
	if (from_kind == TK_PTR && to_kind == TK_PTR)
		return class_ptr_upcast(from, to) || ptr_cast_ok(from, to);
	if (from_kind == TK_PTR || to_kind == TK_PTR) return 0;
	if (type_is_nominal(from) || type_is_nominal(to)) return 0;

	const Type *f = types + from;
	const Type *t = types + to;
	if (f->sign && !t->sign) return 0;
	return t->size > f->size;
}


typedef struct LitVal {
	uint64_t mag;
	int neg;
} LitVal;

static int lit_fits (LitVal v, TypeId type)
{
	const Type *t = &types[type];
	unsigned bits = t->size * 8u;
	uint64_t max;

	if (bits == 0) return 0;
	if (bits > 64) return 0;
	if (t->sign) max = ((uint64_t)1 << (bits - 1)) - 1;
	else max = bits == 64 ? UINT64_MAX : ((uint64_t)1 << bits) - 1;

	if (v.neg) return t->sign && v.mag <= max + 1;
	return v.mag <= max;
}

static uint64_t lit_bits (LitVal v, TypeId type)
{
	const Type *t = &types[type];
	unsigned bits = t->size * 8u;
	uint64_t raw = v.neg ? 0 - v.mag : v.mag;

	if (bits >= 64) return raw;
	raw &= ((uint64_t)1 << bits) - 1;
	if (t->sign && ((raw >> (bits - 1)) & 1))
		raw |= ~(uint64_t)0 << bits;
	return raw;
}

static uint64_t trunc_sext (uint64_t raw, TypeId t)
{
	LitVal v = { 0 };

	v.mag = raw;
	return lit_bits(v, t);
}

int lit_node_bits (Sema *s, ASTNode *n, uint64_t *out)
{
	switch (n->type)
	{
	case NODE_LIT_i64:
	case NODE_LIT_u64:
		*out = n->u64;
		return 1;
	case NODE_LIT_CHAR:
		*out = (uint64_t)(int64_t)n->chr;
		return 1;
	case NODE_CAST:
		if (!lit_node_bits(s, &s->ast->nodes[n->child], out))
			return 0;
		*out = trunc_sext(*out, n->data_type);
		return 1;
	default:
		return 0;
	}
}

int is_literal_node (Sema *s, uint32_t idx)
{
	uint64_t v;
	return lit_node_bits(s, s->ast->nodes + idx, &v);
}

int is_null_value (Sema *s, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	while (n->type == NODE_CAST && n->child != NO_NODE)
		n = s->ast->nodes + n->child;

	return n->type == NODE_LIT_NULL;
}

static void make_fold_lit (ASTNode *n, uint64_t bits, TypeId t)
{
	n->type = types[t].sign ? NODE_LIT_i64 : NODE_LIT_u64;
	n->u64 = bits;
	n->data_type = t;
	n->child = NO_NODE;
}

static uint64_t type_min (TypeId t)
{
	if (type_kind(t) == TK_UNTYPED_INT) return ~(uint64_t)0 << 63;
	return ~(uint64_t)0 << (types[t].size * 8u - 1);
}

static int div_overflows (uint64_t a, uint64_t b, TypeId t)
{
	if (!types[t].sign) return 0;
	if (type_kind(t) != TK_UNTYPED_INT) {
		a = trunc_sext(a, t);
		b = trunc_sext(b, t);
	}
	if ((int64_t)b != -1) return 0;
	return a == type_min(t);
}

static int fold_divmod (uint8_t op, uint64_t a, uint64_t b, TypeId t, uint64_t *out)
{
	if (b == 0) return 0;
	if (div_overflows(a, b, t)) return 0;
	if (types[t].sign) {
		if (op == NODE_DIV) *out = (uint64_t)((int64_t)a / (int64_t)b);
		else *out = (uint64_t)((int64_t)a % (int64_t)b);
		return 1;
	}
	*out = op == NODE_DIV ? a / b : a % b;
	return 1;
}

static int fold_value (uint8_t op, uint64_t a, uint64_t b, TypeId t, uint64_t *out)
{
	switch (op)
	{
	case NODE_ADD: *out = a + b; return 1;
	case NODE_SUB: *out = a - b; return 1;
	case NODE_MUL: *out = a * b; return 1;
	case NODE_AND_A: *out = a & b; return 1;
	case NODE_OR_A: *out = a | b; return 1;
	case NODE_XOR: *out = a ^ b; return 1;
	case NODE_LS:
		if (b >= 64) return 0;
		*out = a << b;
		return 1;
	case NODE_RS:
		if (b >= 64) return 0;
		*out = types[t].sign ? (uint64_t)((int64_t)a >> b) : a >> b;
		return 1;
	case NODE_DIV: case NODE_MOD:
		return fold_divmod(op, a, b, t, out);
	default:
		return 0;
	}
}

static int fold_compare (uint8_t op, uint64_t a, uint64_t b, TypeId t, uint64_t *out)
{
	int sign = types[t].sign;
	int res;

	switch (op)
	{
	case NODE_EQ: res = a == b; break;
	case NODE_NE: res = a != b; break;
	case NODE_GT: res = sign ? (int64_t)a > (int64_t)b : a > b; break;
	case NODE_GE: res = sign ? (int64_t)a >= (int64_t)b : a >= b; break;
	case NODE_LT: res = sign ? (int64_t)a < (int64_t)b : a < b; break;
	case NODE_LE: res = sign ? (int64_t)a <= (int64_t)b : a <= b; break;
	default: return 0;
	}
	*out = res ? 1 : 0;
	return 1;
}

static int fold_float_arith (uint8_t op, double da, double db, int narrow, double *out)
{
	if (narrow) {
		float a = (float)da, b = (float)db, z = 0;

		switch (op)
		{
		case NODE_ADD: z = a + b; break;
		case NODE_SUB: z = a - b; break;
		case NODE_MUL: z = a * b; break;
		case NODE_DIV: z = a / b; break;
		default: return 0;
		}
		*out = (double)z;
		return 1;
	}
	switch (op)
	{
	case NODE_ADD: *out = da + db; return 1;
	case NODE_SUB: *out = da - db; return 1;
	case NODE_MUL: *out = da * db; return 1;
	case NODE_DIV: *out = da / db; return 1;
	default: return 0;
	}
}

static int fold_float_compare (uint8_t op, double a, double b, uint64_t *out)
{
	switch (op)
	{
	case NODE_EQ: *out = a == b; return 1;
	case NODE_NE: *out = a != b; return 1;
	case NODE_GT: *out = a > b; return 1;
	case NODE_GE: *out = a >= b; return 1;
	case NODE_LT: *out = a < b; return 1;
	case NODE_LE: *out = a <= b; return 1;
	default: return 0;
	}
}

static void fold_float_binary (ASTNode *n, ASTNode *l, ASTNode *r)
{
	if (l->type != NODE_LIT_FLOAT || r->type != NODE_LIT_FLOAT) return;
	double a = float_bits(l->u64);
	double b = float_bits(r->u64);

	if (n->type == NODE_AND_L || n->type == NODE_OR_L) {
		int av = a != 0.0, bv = b != 0.0;

		make_fold_lit(n, n->type == NODE_AND_L ? (av && bv) : (av || bv),
				TYPE_UNTYPED_INT);
		return;
	}
	uint64_t res;

	if (fold_float_compare(n->type, a, b, &res)) {
		make_fold_lit(n, res, TYPE_UNTYPED_INT);
		return;
	}
	TypeId t = type_unconst_of(l->data_type);
	double z;

	if (!fold_float_arith(n->type, a, b, types[t].size == 4, &z)) return;
	make_float_lit(n, z, t);
}

static TypeId neg_result_type (ASTNode *c)
{
	if (c->type == NODE_LIT_u64 && c->data_type == TYPE_UNTYPED_UINT) return TYPE_UNTYPED_UINT;
	if (c->type == NODE_LIT_i64 && c->data_type == TYPE_UNTYPED_UINT) return TYPE_UNTYPED_INT;
	return c->data_type;
}

TypeId try_fold_unary (Sema *s, uint32_t idx)
{
	ASTNode *n = &s->ast->nodes[idx];

	if (n->child == NO_NODE) return n->data_type;
	ASTNode *c = s->ast->nodes + n->child;

	if (c->data_type == TYPE_ERROR) return n->data_type;
	if (c->type == NODE_LIT_FLOAT) {
		double a = float_bits(c->u64);

		if (n->type == NODE_NOT_L) {
			make_fold_lit(n, a == 0.0, TYPE_UNTYPED_INT);
			return TYPE_UNTYPED_INT;
		}
		if (n->type == NODE_NEG) {
			TypeId t = type_unconst_of(c->data_type);

			make_float_lit(n, -a, t);
			return t;
		}
		return n->data_type;
	}

	uint64_t a;
	if (!lit_node_bits(s, c, &a)) return n->data_type;

	if (n->type == NODE_NOT_L) {
		make_fold_lit(n, a == 0, TYPE_UNTYPED_INT);
		return TYPE_UNTYPED_INT;
	}

	TypeId t = n->data_type;
	uint64_t v;
	if (n->type == NODE_NEG) {
		t = neg_result_type(c);
		v = 0 - a;
		n->len = (uint16_t)(n->len + c->len);
	} else if (n->type == NODE_NOT_A) {
		v = ~a;
	} else return n->data_type;

	make_fold_lit(n, trunc_sext(v, t), t);
	return t;
}

void try_fold_binary (Sema *s, uint32_t idx)
{
	ASTNode *n = &s->ast->nodes[idx];
	if (n->child == NO_NODE) return;
	ASTNode *l = &s->ast->nodes[n->child];
	if (l->next_bro == NO_NODE) return;
	ASTNode *r = &s->ast->nodes[l->next_bro];

	if (l->data_type == TYPE_ERROR || r->data_type == TYPE_ERROR) return;

	if (type_is_float(l->data_type) && type_is_float(r->data_type)) {
		fold_float_binary(n, l, r);
		return;
	}

	uint64_t a;
	int l_lit = lit_node_bits(s, l, &a);
	uint64_t b;
	if (!lit_node_bits(s, r, &b)) return;

	if ((n->type == NODE_DIV || n->type == NODE_MOD) && b == 0 && !l_lit) {
		error_report(s->err, ERR_ERROR, node_loc(r), "division by zero");
		n->data_type = TYPE_ERROR;
		return;
	}
	if (!l_lit) return;
	if (n->type == NODE_AND_L || n->type == NODE_OR_L) {
		uint64_t v = n->type == NODE_AND_L ? (a != 0 && b != 0) : (a != 0 || b != 0);
		make_fold_lit(n, v, TYPE_UNTYPED_INT);
		return;
	}
	TypeId t = l->data_type;
	if ((n->type == NODE_DIV || n->type == NODE_MOD) && b == 0) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"division by zero in constant expression");
		n->data_type = TYPE_ERROR;
		return;
	}

	uint64_t v;
	if (fold_compare(n->type, a, b, t, &v)) {
		make_fold_lit(n, v, TYPE_UNTYPED_INT);
		return;
	}
	if (fold_value(n->type, a, b, t, &v)) {
		uint64_t bits = type_kind(t) == TK_UNTYPED_INT ? v : trunc_sext(v, t);
		make_fold_lit(n, bits, t);
	}
}

static int lit_magnitude (ASTNode *lit, LitVal *v)
{
	v->neg = 0;

	switch (lit->type)
	{
	case NODE_LIT_i64:
		v->mag = lit->u64;
		if (lit->i64 < 0 && lit->data_type != TYPE_UNTYPED_UINT) {
			v->neg = 1;
			v->mag = 0 - lit->u64;
		}
		return 1;
	case NODE_LIT_u64:
		v->mag = lit->u64;
		return 1;
	case NODE_LIT_CHAR:
		v->neg = lit->chr < 0;
		v->mag = v->neg ? 0 - (uint64_t)(int64_t)lit->chr : (uint64_t)lit->chr;
		return 1;
	default:
		return 0;
	}
}

static int flex_literal (Sema *s, uint32_t idx, LitVal *v)
{
	ASTNode *n = &s->ast->nodes[idx];
	int negated = n->type == NODE_NEG;
	ASTNode *lit = negated ? &s->ast->nodes[n->child] : n;

	if (!lit_magnitude(lit, v)) return 0;
	if (!negated) return 1;
	if (v->neg) return 0;
	v->neg = v->mag != 0;
	return 1;
}

typedef struct DispBuf {
	char *data;
	size_t len;
	size_t cap;
} DispBuf;

typedef struct DispRing {
	char data[4096];
} DispRing;

static DispRing disp_ring[8];
static int disp_next;

static void disp_put (DispBuf *b, const char *s, size_t n)
{
	if (b->len >= b->cap) return;
	if (n > b->cap - b->len - 1) n = b->cap - b->len - 1;
	memcpy(b->data + b->len, s, n);
	b->len += n;
	b->data[b->len] = '\0';
}

static int disp_hex (char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static void disp_seg (DispBuf *b, const char *s, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		if (s[i] == '$' && i + 2 < n) {
			int hi = disp_hex(s[i + 1]);
			int lo = disp_hex(s[i + 2]);

			if (hi >= 0 && lo >= 0) {
				char c = (char)((hi << 4) | lo);
				disp_put(b, &c, 1);
				i += 2;
				continue;
			}
		}
		disp_put(b, s + i, 1);
	}
}

static int disp_r2_mod (DispBuf *b, const char *s, size_t len, size_t *used)
{
	size_t pos = 0;
	int first = 1;

	while (pos < len && s[pos] != '_') {
		if (s[pos] < '0' || s[pos] > '9') return 0;
		size_t n = 0;

		while (pos < len && s[pos] >= '0' && s[pos] <= '9') {
			n = n * 10 + (size_t)(s[pos] - '0');
			pos++;
			if (n > len) return 0;
		}
		if (!n || pos + n > len) return 0;
		if (!first) disp_put(b, "/", 1);
		disp_seg(b, s + pos, n);
		pos += n;
		first = 0;
	}
	if (pos == 0) return 0;
	*used = pos;
	return 1;
}

static int disp_c_mod (DispBuf *b, const char *s, size_t len, size_t *used)
{
	for (size_t i = 1; i < len; i++) {
		if (s[i] != '_' || i + 1 >= len || s[i + 1] < '0' || s[i + 1] > '9')
			continue;
		size_t p = i + 1;
		size_t n = 0;

		while (p < len && s[p] >= '0' && s[p] <= '9') {
			n = n * 10 + (size_t)(s[p] - '0');
			p++;
		}
		if (n && p + n == len) {
			disp_put(b, s, i);
			*used = i;
			return 1;
		}
	}
	return 0;
}

static int disp_mangled (DispBuf *b, const char *name, uint16_t len)
{
	if (len < 8 || memcmp(name, "_r2_", 4) != 0 || name[5] != '_') return 0;
	char kind = name[4];

	if (!(kind == 's' || kind == 'u' || kind == 'e' || kind == 'a'
			|| kind == 'n' || kind == 'c')) return 0;
	char mod[384];
	DispBuf mb = { mod, 0, sizeof(mod) };

	mod[0] = '\0';
	const char *rest = name + 6;
	size_t rlen = (size_t)len - 6;
	size_t mlen = 0;

	if (!(kind == 'c' ? disp_c_mod(&mb, rest, rlen, &mlen)
			: disp_r2_mod(&mb, rest, rlen, &mlen))) return 0;
	if (mlen >= rlen || rest[mlen] != '_') return 0;
	size_t p = mlen + 1;
	size_t n = 0;

	if (p >= rlen || rest[p] < '0' || rest[p] > '9') return 0;
	while (p < rlen && rest[p] >= '0' && rest[p] <= '9') {
		n = n * 10 + (size_t)(rest[p] - '0');
		p++;
	}
	if (!n || p + n != rlen) return 0;
	disp_put(b, mod, mb.len);
	disp_put(b, "::", 2);
	disp_put(b, rest + p, n);
	return 1;
}

static void disp_type_rec (DispBuf *b, TypeId t, int depth);

static void disp_array (DispBuf *b, TypeId t, int depth)
{
	uint32_t counts[16];
	uint8_t slices[16];
	int rank = 0;

	while (rank < 16 && (type_kind(t) == TK_ARRAY || type_kind(t) == TK_SLICE)) {
		counts[rank] = types[t].count;
		slices[rank] = (uint8_t)(type_kind(t) == TK_SLICE);
		t = types[t].base;
		rank++;
	}
	disp_type_rec(b, t, depth + 1);
	for (int i = 0; i < rank; i++) {
		if (slices[i]) {
			disp_put(b, "[]", 2);
			continue;
		}
		char num[24];
		int n = snprintf(num, sizeof(num), "[%u]", (unsigned)counts[i]);

		if (n > 0) disp_put(b, num, (size_t)n);
	}
}

static void disp_fn (DispBuf *b, Type *fn, int depth)
{
	disp_put(b, "fn(", 3);
	for (uint16_t i = 0; i < fn->param_count; i++) {
		if (i) disp_put(b, ", ", 2);
		disp_type_rec(b, fn->params[i], depth + 1);
	}
	if (fn->fn_variadic) disp_put(b, fn->param_count ? ", ..." : "...", fn->param_count ? 5 : 3);
	disp_put(b, ")", 1);
	if (fn->ret_count == 1) {
		disp_put(b, " : ", 3);
		disp_type_rec(b, fn->rets[0], depth + 1);
	} else if (fn->ret_count > 1) {
		disp_put(b, " : (", 4);
		for (uint16_t i = 0; i < fn->ret_count; i++) {
			if (i) disp_put(b, ", ", 2);
			disp_type_rec(b, fn->rets[i], depth + 1);
		}
		disp_put(b, ")", 1);
	}
}

static void disp_type_rec (DispBuf *b, TypeId t, int depth)
{
	if (depth > 64) {
		disp_put(b, "?", 1);
		return;
	}
	int ptrs = 0;

	while (t >= TYPE_COUNT && t < type_count && !types[t].is_const
			&& type_kind(t) == TK_PTR) {
		ptrs++;
		t = types[t].base;
	}
	for (int i = 0; i < ptrs; i++) disp_put(b, "ptr ", 4);
	if (t >= type_count) {
		disp_put(b, "?", 1);
		return;
	}
	if (t < TYPE_COUNT) {
		if (t == TYPE_UNTYPED_INT) t = TYPE_i64;
		else if (t == TYPE_UNTYPED_UINT) t = TYPE_u64;
		else if (t == TYPE_UNTYPED_CHAR) t = TYPE_i8;
		disp_put(b, types[t].name, types[t].len);
		return;
	}
	Type *ty = types + t;

	if (ty->is_const) {
		disp_put(b, "const ", 6);
		disp_type_rec(b, ty->plain, depth + 1);
	} else if (ty->kind == TK_ARRAY || ty->kind == TK_SLICE) {
		disp_array(b, t, depth);
	} else if (ty->kind == TK_FN) {
		disp_fn(b, ty, depth);
	} else if (!disp_mangled(b, ty->name, ty->len)) {
		disp_put(b, ty->name, ty->len);
	}
}

const char *type_display_name (TypeId type)
{
	int idx = disp_next;
	DispBuf b = { disp_ring[idx].data, 0, sizeof(disp_ring[idx].data) };

	disp_ring[idx].data[0] = '\0';
	disp_next = (disp_next + 1) & 7;
	disp_type_rec(&b, type, 0);
	return b.data;
}

static void err_lit_out_of_range (Sema *s, ASTNode *n, LitVal v, TypeId to)
{
	const char *name = type_display_name(to);
	if (v.neg && !types[to].sign)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"literal -%llu does not fit in type %s;"
				" %s is unsigned and cannot hold a negative value;"
				" use an explicit cast with 'as' to reinterpret the bits",
				(unsigned long long)v.mag, name, name);
	else if (v.neg) error_report(s->err, ERR_ERROR, node_loc(n),
			"literal -%llu does not fit in type %s;"
			" use an explicit cast with 'as' to reinterpret the bits",
			(unsigned long long)v.mag, name);
	else if (types[to].sign && v.mag > INT64_MAX)
		error_report(s->err, ERR_ERROR, node_loc(n),
				"literal %llu does not fit in type %s;"
				" it is too large (the 'u' suffix makes it a u64 literal)",
				(unsigned long long)v.mag, name);
	else error_report(s->err, ERR_ERROR, node_loc(n),
			"literal %llu does not fit in type %s;"
			" use an explicit cast with 'as' to reinterpret the bits",
			(unsigned long long)v.mag, name);
}

static int enum_value_form (Sema *s, uint32_t idx)
{
	ASTNode *n = &s->ast->nodes[idx];

	switch (n->type)
	{
	case NODE_LIT_i64: case NODE_LIT_u64: case NODE_LIT_CHAR:
		return 1;
	case NODE_NEG: case NODE_NOT_A: case NODE_CAST:
		return n->child != NO_NODE && enum_value_form(s, n->child);
	default:
		return 0;
	}
}

static int concrete_fits (uint64_t bits, TypeId from, TypeId to)
{
	unsigned to_bits = types[to].size * 8u;
	uint64_t max;
	int64_t min;

	if (types[from].sign) {
		int64_t v = (int64_t)bits;

		if (!types[to].sign) return v >= 0;
		min = to_bits == 64 ? INT64_MIN
				: -(int64_t)((uint64_t)1 << (to_bits - 1));
		max = to_bits == 64 ? INT64_MAX
				: ((uint64_t)1 << (to_bits - 1)) - 1;
		return v >= min && v <= (int64_t)max;
	}

	if (types[to].sign)
		max = to_bits == 64 ? INT64_MAX
				: ((uint64_t)1 << (to_bits - 1)) - 1;
	else max = to_bits == 64 ? UINT64_MAX
			: ((uint64_t)1 << to_bits) - 1;
	return bits <= max;
}

int enum_const_value (Sema *s, uint32_t idx, TypeId enum_id, uint64_t *out)
{
	ASTNode *n = &s->ast->nodes[idx];

	if (!enum_value_form(s, idx)) {
		error_report(s->err, ERR_ERROR, node_loc(n),
				"enum variant value must be a literal, optionally negated, complemented or cast");
		return 0;
	}

	TypeId type = check_expr(s, idx);
	if (type == TYPE_ERROR) return 0;

	if (type_kind(type) == TK_UNTYPED_INT) {
		LitVal v;

		if (!flex_literal(s, idx, &v)) return 0;
		if (!lit_fits(v, enum_id)) {
			err_lit_out_of_range(s, n, v, enum_id);
			return 0;
		}
		*out = lit_bits(v, enum_id);
		return 1;
	}

	uint64_t bits;
	if (!lit_node_bits(s, n, &bits)) return 0;
	if (!concrete_fits(bits, type, enum_id)) {
		LitVal v;

		v.neg = types[type].sign && (int64_t)bits < 0;
		v.mag = v.neg ? 0 - bits : bits;
		err_lit_out_of_range(s, n, v, enum_id);
		return 0;
	}

	*out = trunc_sext(bits, enum_id);
	return 1;
}

static int sema_retag_float (Sema *s, uint32_t idx, TypeId to)
{
	ASTNode *n = &s->ast->nodes[idx];
	double value;

	if (n->data_type == TYPE_ERROR) return 1;
	if (n->type == NODE_LIT_FLOAT) {
		value = float_bits(n->u64);
	} else {
		LitVal v;

		if (!flex_literal(s, idx, &v)) return 0;
		value = v.neg ? -(double)v.mag : (double)v.mag;
	}
	if (types[to].size == 4) {
		float f = (float)value;

		if (!is_inf_double(value) && is_inf_double((double)f))
			error_report(s->err, ERR_WARNING, node_loc(n),
					"literal does not fit in type f32; it is rounded to infinity");
		value = (double)f;
	}
	make_float_lit(n, value, to);
	return 1;
}

static int retag_literal (Sema *s, uint32_t idx, TypeId to)
{
	ASTNode *n = s->ast->nodes + idx;
	LitVal v;

	if (type_is_float(to)) return sema_retag_float(s, idx, to);
	if (n->data_type == TYPE_ERROR) return 1;
	if (!flex_literal(s, idx, &v)) return 0;

	uint64_t raw = lit_bits(v, to);
	if (!lit_fits(v, to)) {
		err_lit_out_of_range(s, n, v, to);
		n->u64 = raw;
		if (n->type != NODE_LIT_u64) n->type = NODE_LIT_i64;
		n->data_type = TYPE_ERROR;
		n->child = NO_NODE;
		return 1;
	}

	if (n->type == NODE_LIT_u64 && !types[n->data_type].sign
			&& types[to].sign) {
		error_report(s->err, ERR_WARNING, node_loc(n),
				"unsigned literal used as signed type %s; remove the 'u' suffix",
				type_display_name(to));
	}

	n->u64 = raw;
	if (n->type != NODE_LIT_u64) n->type = NODE_LIT_i64;
	n->data_type = to;
	n->child = NO_NODE;
	return 1;
}

static const uint8_t flex_op[NODE_COUNT] = {
	[NODE_NEG] = 1, [NODE_NOT_A] = 1,
	[NODE_ADD] = 2, [NODE_SUB] = 2, [NODE_MUL] = 2, [NODE_DIV] = 2, [NODE_MOD] = 2,
	[NODE_AND_A] = 2, [NODE_OR_A] = 2, [NODE_XOR] = 2,
	[NODE_LS] = 3, [NODE_RS] = 3
};

static void retag_expr (Sema *s, uint32_t idx, TypeId to);

static void retag_flex (Sema *s, uint32_t idx, TypeId to)
{
	if (idx != NO_NODE && type_kind(s->ast->nodes[idx].data_type) == TK_UNTYPED_INT)
		retag_expr(s, idx, to);
}

static void retag_expr (Sema *s, uint32_t idx, TypeId to)
{
	if (idx == NO_NODE) return;

	ASTNode *n = s->ast->nodes + idx;
	uint32_t child = n->child;
	if (retag_literal(s, idx, to)) return;

	if (n->type == NODE_DOT && type_kind(n->data_type) == TK_UNTYPED_INT) {
		n->data_type = to;
		return;
	}

	n->data_type = to;
	if (n->type == NODE_TERNARY) {
		uint32_t rhs = s->ast->nodes[child].next_bro;
		retag_flex(s, rhs, to);
		retag_flex(s, s->ast->nodes[rhs].next_bro, to);
		return;
	}
	retag_flex(s, child, to);
	if (flex_op[n->type] == 2) retag_flex(s, s->ast->nodes[child].next_bro, to);
}

static TypeId default_type (TypeId type)
{
	switch (type)
	{
	case TYPE_UNTYPED_INT: return TYPE_i64;
	case TYPE_UNTYPED_UINT: return TYPE_u64;
	case TYPE_UNTYPED_CHAR: return TYPE_i8;
	default: return type;
	}
}

TypeId finalize_type (Sema *s, uint32_t idx, TypeId type)
{
	TypeId to = default_type(type);

	if (to != type) retag_expr(s, idx, to);
	return to;
}

uint32_t force_cast (Sema *s, uint32_t child, TypeId child_type, TypeId target, int *ok)
{
	TypeKind target_kind = type_kind(target);

	*ok = 1;
	if (child_type == target || child_type == TYPE_ERROR || target == TYPE_ERROR)
		return child;
	if (type_is_float(target) && s->ast->nodes[child].type == NODE_LIT_FLOAT) {
		sema_retag_float(s, child, target);
		return child;
	}
	if (target == TYPE_ANY && type_kind(child_type) == TK_UNTYPED_INT) {
		finalize_type(s, child, child_type);
		return sema_wrap_cast(s, child, target);
	}
	if (types[target].size && type_kind(child_type) == TK_UNTYPED_INT
			&& target_kind != TK_PTR && type_ptr_repr(target) == TYPE_ERROR
			&& target_kind != TK_NULL
			&& target_kind != TK_STR && target_kind != TK_VOID
			&& target_kind != TK_STRUCT && target_kind != TK_CLASS
			&& target_kind != TK_ARRAY && target_kind != TK_SLICE) {
		retag_expr(s, child, target);
		return child;
	}
	if (!sema_implicit_cast_ok(child_type, target)) {
		*ok = 0;
		return child;
	}
	if (type_kind(child_type) == TK_ARRAY || type_kind(child_type) == TK_SLICE)
		agg_untrack_root(s, child);
	return sema_wrap_cast(s, child, target);
}

static TypeId common_type (TypeId l, TypeId r)
{
	int l_flex = type_kind(l) == TK_UNTYPED_INT;
	int r_flex = type_kind(r) == TK_UNTYPED_INT;

	l = type_unconst_of(l);
	r = type_unconst_of(r);
	if (type_kind(l) == TK_PTR && type_kind(r) == TK_PTR) {
		if (type_unconst_of(types[l].base) == TYPE_VOID) return l;
		if (type_unconst_of(types[r].base) == TYPE_VOID) return r;
	}

	if (l_flex != r_flex) return l_flex ? r : l;
	if (sema_implicit_cast_ok(l, r)) return r;
	if (sema_implicit_cast_ok(r, l)) return l;
	if (l_flex && r_flex) return types[l].sign ? r : l;
	return TYPE_ERROR;
}

static void convert_operand (Sema *s, uint32_t *idx, TypeId *type, TypeId to)
{
	if (type_kind(*type) == TK_UNTYPED_INT) {
		retag_expr(s, *idx, to);
	} else if (type_is_float(to) && s->ast->nodes[*idx].type == NODE_LIT_FLOAT) {
		sema_retag_float(s, *idx, to);
	} else {
		*idx = sema_wrap_cast(s, *idx, to);
	}
	*type = to;
}

int unify_operands (UnifyCtx *c)
{
	TypeId to = common_type(*c->l, *c->r);

	if (to != TYPE_ERROR && type_is_float(*c->l) && type_is_float(*c->r)) {
		int l_lit = c->s->ast->nodes[*c->left].type == NODE_LIT_FLOAT;
		int r_lit = c->s->ast->nodes[*c->right].type == NODE_LIT_FLOAT;

		if (l_lit != r_lit)
			to = type_unconst_of(l_lit ? *c->r : *c->l);
	}
	if (to == TYPE_ERROR) {
		error_report(c->s->err, ERR_ERROR, node_loc(c->s->ast->nodes + c->idx),
				"type mismatch: %s vs %s (use 'as' to convert explicitly)",
				type_display_name(*c->l), type_display_name(*c->r));
		return 0;
	}
	if (*c->l != to) convert_operand(c->s, c->left, c->l, to);
	if (*c->r != to) convert_operand(c->s, c->right, c->r, to);
	return 1;
}
