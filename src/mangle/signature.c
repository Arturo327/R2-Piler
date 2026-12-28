#include "mangle/signature.h"

#include <stdio.h>
#include <string.h>

#include "mangle/mangle.h"
#include "parser/operators.h"
#include "type.h"

typedef struct SigBuf {
	Arena *arena;
	char *data;
	size_t len;
	size_t cap;
} SigBuf;

static void sig_put (SigBuf *b, const char *s, size_t n)
{
	size_t need = b->len + n + 1;

	if (need > b->cap) {
		size_t cap = b->cap ? b->cap : 32;

		while (cap < need) cap <<= 1;
		b->data = b->cap ? arena_realloc(b->arena, b->data, b->cap, cap)
				: arena_alloc(b->arena, cap);
		b->cap = cap;
	}
	memcpy(b->data + b->len, s, n);
	b->len += n;
}

static char *sig_end (SigBuf *b)
{
	sig_put(b, "", 0);
	b->data[b->len] = '\0';
	return b->data;
}

static void sig_num (SigBuf *b, uint32_t value)
{
	char digits[12];
	int len = snprintf(digits, sizeof(digits), "%u", value);

	sig_put(b, digits, (size_t)len);
}

static int decl_top_level (AST *ast, uint32_t decl)
{
	if (decl == NO_NODE || decl >= ast->count) return 0;
	for (uint32_t n = ast->nodes[0].child; n != NO_NODE; n = ast->nodes[n].next_bro)
		if (n == decl) return 1;
	return 0;
}

static int type_tag (TypeId t)
{
	if (t == TYPE_ANY) return 'Y';
	if (t == TYPE_STR) return 'Z';
	switch (type_kind(t))
	{
	case TK_VOID: return 'V';
	case TK_ENUM: return 'E';
	case TK_NEWTYPE: return 'N';
	case TK_CLASS: return 'C';
	case TK_STRUCT: return types[t].is_union ? 'U' : 'T';
	default: return 0;
	}
}

static int sig_type (SigBuf *b, AST *ast, const char *mod, TypeId t);

static void sig_nominal (SigBuf *b, AST *ast, const char *mod, TypeId t, int tag)
{
	uint32_t decl = types[t].decl;
	char mark[2] = { (char)tag, 0 };

	sig_put(b, mark, 1);
	if (decl != NO_NODE && decl < ast->count
			&& (ast->nodes[decl].flags & NODE_FLAG_IMPORTED)) {
		sig_put(b, ast->nodes[decl].str, ast->nodes[decl].len);
		return;
	}
	if (!decl_top_level(ast, decl) || (ast->nodes[decl].flags & NODE_FLAG_EXPORT)) {
		sig_put(b, types[t].name, types[t].len);
		return;
	}
	const char *kind = tag == 'E' ? "e" : tag == 'N' ? "n" : tag == 'U' ? "u" : "s";
	MangleName m = { .kind = kind, .mod = mod,
			.a = types[t].name, .alen = types[t].len };
	char *sym = mangle_symbol(b->arena, &m);

	sig_put(b, sym, strlen(sym));
}

static void sig_fn_type (SigBuf *b, AST *ast, const char *mod, TypeId t)
{
	Type *fn = types + t;

	sig_put(b, "f", 1);
	sig_num(b, fn->param_count);
	for (uint16_t i = 0; i < fn->param_count; i++)
		sig_type(b, ast, mod, fn->params[i]);
	if (fn->fn_variadic) sig_put(b, "X", 1);
	sig_put(b, "R", 1);
	sig_num(b, fn->ret_count);
	for (uint16_t i = 0; i < fn->ret_count; i++)
		sig_type(b, ast, mod, fn->rets[i]);
}

static int sig_scalar (SigBuf *b, AST *ast, const char *mod, TypeId t)
{
	switch (type_kind(t))
	{
	case TK_INT: case TK_FLOAT:
		sig_put(b, types[t].name, types[t].len);
		return 1;
	case TK_UNTYPED_INT: {
		const char *name = t == TYPE_UNTYPED_UINT ? "u64"
				: t == TYPE_UNTYPED_CHAR ? "i8" : "i64";

		sig_put(b, name, 3);
		return 1;
	}
	case TK_PTR:
		sig_put(b, "p", 1);
		return sig_type(b, ast, mod, types[t].base);
	case TK_ARRAY:
		sig_put(b, "a", 1);
		sig_num(b, types[t].count);
		return sig_type(b, ast, mod, types[t].base);
	case TK_SLICE:
		sig_put(b, "s", 1);
		return sig_type(b, ast, mod, types[t].base);
	case TK_NULL:
		sig_put(b, "0", 1);
		return 1;
	default:
		return 0;
	}
}

static int sig_type (SigBuf *b, AST *ast, const char *mod, TypeId t)
{
	if (t == TYPE_ERROR || t >= type_count) return 0;
	if (type_is_const(t)) {
		char mark = 'K';

		sig_put(b, &mark, 1);
		return sig_type(b, ast, mod, type_unconst_of(t));
	}
	if (type_kind(t) == TK_ALIAS) return sig_type(b, ast, mod, type_canon(t));
	int tag = type_tag(t);

	if (tag == 'V' || tag == 'Z' || tag == 'Y') {
		char mark = (char)tag;

		sig_put(b, &mark, 1);
		return 1;
	}
	if (tag) {
		sig_nominal(b, ast, mod, t, tag);
		return 1;
	}
	if (type_kind(t) == TK_FN) {
		sig_fn_type(b, ast, mod, t);
		return 1;
	}
	return sig_scalar(b, ast, mod, t);
}

static void sig_param (SigBuf *b, AST *ast, const char *mod, ASTNode *p, int variadic)
{
	if (p->flags & NODE_FLAG_REF_LOWERED) {
		sig_put(b, "r", 1);
		sig_type(b, ast, mod, types[p->data_type].base);
	} else if (variadic) {
		sig_put(b, "v", 1);
		sig_type(b, ast, mod, types[p->data_type].base);
	} else sig_type(b, ast, mod, type_unconst_of(p->data_type));
}

char *fn_signature_suffix (Arena *arena, AST *ast, const char *mod, uint32_t fn_idx)
{
	SigBuf b = { arena, NULL, 0, 0 };
	ASTNode *fn = ast->nodes + fn_idx;
	uint32_t param = ast->nodes[fn->child].child;
	int typed = (ast->nodes[fn->child].flags & NODE_FLAG_VARARG_TYPED) != 0;
	uint16_t count = 0;

	for (uint32_t p = param; p != NO_NODE; p = ast->nodes[p].next_bro) count++;
	sig_num(&b, count);
	while (param != NO_NODE) {
		ASTNode *p = ast->nodes + param;

		sig_param(&b, ast, mod, p, typed && p->next_bro == NO_NODE);
		param = p->next_bro;
	}
	return sig_end(&b);
}

char *type_args_key (Arena *arena, AST *ast, const char *mod,
		const TypeId *args, uint16_t count)
{
	SigBuf b = { arena, NULL, 0, 0 };

	for (uint16_t i = 0; i < count; i++) {
		if (i) sig_put(&b, ",", 1);
		sig_type(&b, ast, mod, args[i]);
	}
	return sig_end(&b);
}

char *mangle_with_signature (Arena *arena, const char *base, const char *sig)
{
	size_t blen = strlen(base);
	size_t slen = strlen(sig);
	char *out = arena_alloc(arena, blen + slen + 2);

	memcpy(out, base, blen);
	out[blen] = '_';
	memcpy(out + blen + 1, sig, slen);
	out[blen + slen + 1] = '\0';
	return out;
}

static uint32_t class_scope_head (AST *ast, TypeId owner)
{
	if (owner >= type_count) return NO_NODE;
	uint32_t decl = types[owner].decl;
	if (decl >= ast->count || ast->nodes[decl].type != NODE_CLASS_DEC)
		return NO_NODE;
	return ast->nodes[decl].child;
}

char *method_symbol_name (Arena *arena, AST *ast, const char *mod,
		const MangleMethod *m)
{
	ASTNode *fn = ast->nodes + m->fn_idx;
	Type *cls = types + m->owner;
	char *base;

	if (m->link) {
		base = (char *)m->link;
	} else {
		MangleName name = {
			.kind = "m", .mod = mod,
			.a = cls->name, .alen = cls->len,
			.b = fn->str, .blen = fn->len
		};

		base = mangle_symbol(arena, &name);
	}
	if (!m->is_public
			&& !fn_name_shared(ast, class_scope_head(ast, m->owner), m->fn_idx, 1))
		return base;
	return mangle_with_signature(arena, base,
			fn_signature_suffix(arena, ast, mod, m->fn_idx));
}

static int class_special_shared (AST *ast, TypeId owner, uint32_t fn_idx)
{
	ASTNode *fn = ast->nodes + fn_idx;
	uint16_t special = fn->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY);
	uint32_t decl, all = 0, pub = 0;
	int priv = (fn->flags & NODE_FLAG_PRIV) != 0;

	if (owner >= type_count) return 0;
	decl = types[owner].decl;
	if (decl >= ast->count || ast->nodes[decl].type != NODE_CLASS_DEC) return 0;
	for (uint32_t m = ast->nodes[decl].child; m != NO_NODE;
			m = ast->nodes[m].next_bro) {
		ASTNode *d = ast->nodes + m;

		if (d->type != NODE_FN_DEC || d->op != fn->op) continue;
		if ((d->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)) != special) continue;
		all++;
		if (!(d->flags & NODE_FLAG_PRIV)) pub++;
	}
	return priv ? all > 1 : pub > 1;
}

char *class_special_symbol (Arena *arena, AST *ast, const char *mod,
		TypeId owner, uint32_t fn_idx, const char *link)
{
	ASTNode *fn = ast->nodes + fn_idx;
	const char *canon = op_canon(fn->op);
	char *base;

	if (fn->op == OP_NONE)
		canon = (fn->flags & NODE_FLAG_INIT) ? "init" : "destroy";
	if (link) {
		base = (char *)link;
	} else {
		Type *cls = types + owner;

		base = mangle_class_special(arena, mod, cls->name, cls->len, canon);
	}
	if (!class_special_shared(ast, owner, fn_idx)) return base;
	return mangle_with_signature(arena, base,
			fn_signature_suffix(arena, ast, mod, fn_idx));
}

int fn_name_shared (AST *ast, uint32_t scope_head, uint32_t fn_idx, int method)
{
	ASTNode *fn = ast->nodes + fn_idx;
	uint32_t count = 0;

	for (uint32_t n = scope_head; n != NO_NODE; n = ast->nodes[n].next_bro) {
		ASTNode *d = ast->nodes + n;
		int is_method = (d->flags & NODE_FLAG_METHOD) != 0;

		if (d->type != NODE_FN_DEC || is_method != (method != 0)) continue;
		if (d->op != OP_NONE) continue;
		if (d->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)) continue;
		if (d->len == fn->len && memcmp(d->str, fn->str, fn->len) == 0) count++;
	}
	return count > 1;
}
