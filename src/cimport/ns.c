#include <stdio.h>
#include <string.h>

#include "cimport/internal.h"

#include <stdio.h>
#include <string.h>

char *cimp_copy (Arena *a, const char *s, uint16_t len)
{
	char *out = arena_alloc(a, (size_t)len + 1);

	if (len) memcpy(out, s, len);
	out[len] = '\0';
	return out;
}

uint32_t cimp_ns_find (CImport *ci, const char *name, uint16_t len)
{
	for (uint32_t i = 0; i < ci->ns_count; i++)
		if (ci->namespaces[i].name_len == len
				&& memcmp(ci->namespaces[i].name, name, len) == 0)
			return i;
	return CIMP_NO_NS;
}

uint32_t cimp_ns_of_node (CImport *ci, uint32_t node)
{
	if (node == NO_NODE) return CIMP_NO_NS;
	for (uint32_t i = 0; i < ci->ns_count; i++)
		for (uint32_t k = 0; k < ci->namespaces[i].node_count; k++)
			if (ci->namespaces[i].nodes[k] == node) return i;
	return CIMP_NO_NS;
}

const char *cimp_ns_spelling (CImport *ci, uint32_t node, uint16_t *len)
{
	if (node == NO_NODE) return NULL;
	for (uint32_t i = 0; i < ci->ns_count; i++) {
		CImportNamespace *ns = ci->namespaces + i;

		for (uint32_t k = 0; k < ns->name_count; k++)
			if (ns->names[k].node == node) {
				*len = ns->names[k].len;
				return ns->names[k].spell;
			}
	}
	return NULL;
}

uint32_t cimp_ns_new (CImport *ci, Arena *a, const char *name, uint16_t len)
{
	if (ci->ns_count >= ci->ns_cap) {
		uint32_t old = ci->ns_cap;

		ci->ns_cap = old ? old << 1 : 4;
		ci->namespaces = arena_realloc(a, ci->namespaces,
				sizeof(CImportNamespace) * old,
				sizeof(CImportNamespace) * ci->ns_cap);
	}
	uint32_t idx = ci->ns_count++;
	CImportNamespace *ns = ci->namespaces + idx;

	memset(ns, 0, sizeof(*ns));
	ns->name = cimp_copy(a, name, len);
	ns->name_len = len;
	ns->module = CIMP_NO_NS;
	return idx;
}
typedef struct SigBuf {
	Arena *a;
	char *data;
	size_t len;
	size_t cap;
} SigBuf;

static void sig_put (SigBuf *b, const char *s, size_t n)
{
	if (b->len + n + 1 > b->cap) {
		size_t cap = b->cap ? b->cap * 2 : 64;

		while (cap < b->len + n + 1) cap *= 2;
		b->data = b->data ? arena_realloc(b->a, b->data, b->cap, cap)
				: arena_alloc(b->a, cap);
		b->cap = cap;
	}
	memcpy(b->data + b->len, s, n);
	b->len += n;
	b->data[b->len] = '\0';
}

static void sig_str (SigBuf *b, const char *s, size_t n)
{
	char hdr[24];
	int k = snprintf(hdr, sizeof(hdr), "%zu:", n);

	sig_put(b, hdr, (size_t)k);
	if (n && s) sig_put(b, s, n);
}

static inline void sig_num (SigBuf *b, uint64_t v)
{
	char hdr[24];
	int k = snprintf(hdr, sizeof(hdr), "#%llu;", (unsigned long long)v);

	sig_put(b, hdr, (size_t)k);
}

static const char *key_for_sym (CImport *ci, const char *sym, uint16_t len, uint16_t *klen)
{
	for (uint32_t i = 0; i < ci->node_key_count; i++) {
		CImportNodeKey *nk = ci->node_keys + i;

		if (nk->sym_len != len || memcmp(nk->sym, sym, len) != 0) continue;
		if (nk->key_idx >= ci->ckey_count) return NULL;
		*klen = ci->ckeys[nk->key_idx].key_len;
		return ci->ckeys[nk->key_idx].key;
	}
	return NULL;
}

static void sig_type (CImport *ci, AST *ast, SigBuf *b, uint32_t owner, uint16_t tn, TypeId dt, int depth);

static void sig_expr (CImport *ci, AST *ast, SigBuf *b, uint32_t idx, int depth)
{
	if (idx == NO_NODE || depth > 32) {
		sig_put(b, "?", 1);
		return;
	}
	ASTNode *n = ast->nodes + idx;
	const char *tag = "e";

	switch (n->type) {
	case NODE_LIT_i64: case NODE_LIT_u64: sig_put(b, "i", 1); sig_num(b, n->u64); return;
	case NODE_LIT_CHAR: sig_put(b, "c", 1); sig_num(b, (uint8_t)n->chr); return;
	case NODE_ID: sig_put(b, "n", 1); sig_str(b, n->str, n->len); return;
	case NODE_NEG: tag = "-"; break;
	case NODE_NOT_A: tag = "~"; break;
	case NODE_CAST: tag = "t"; break;
	case NODE_ADD: tag = "+"; break;
	case NODE_SUB: tag = "-"; break;
	case NODE_MUL: tag = "*"; break;
	case NODE_DIV: tag = "/"; break;
	case NODE_MOD: tag = "%"; break;
	case NODE_LS: tag = "<"; break;
	case NODE_RS: tag = ">"; break;
	case NODE_AND_A: tag = "&"; break;
	case NODE_OR_A: tag = "|"; break;
	case NODE_XOR: tag = "^"; break;
	default: break;
	}
	sig_put(b, "(", 1);
	sig_put(b, tag, strlen(tag));
	sig_put(b, ")", 1);
	for (uint32_t c = n->child; c != NO_NODE; c = ast->nodes[c].next_bro)
		sig_expr(ci, ast, b, c, depth + 1);
}

static void sig_type_ref (CImport *ci, ASTNode *n, SigBuf *b)
{
	uint16_t klen = 0;
	const char *key = key_for_sym(ci, n->str, n->len, &klen);

	sig_put(b, "K", 1);
	if (key) sig_str(b, key, klen);
	else sig_str(b, n->str, n->len);
}

static void sig_type_fn (CImport *ci, AST *ast, SigBuf *b, ASTNode *n, int depth)
{
	sig_put(b, "F", 1);
	sig_num(b, n->sym);
	sig_num(b, n->u64);
	sig_num(b, n->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED));
	for (uint32_t c = n->child; c != NO_NODE; c = ast->nodes[c].next_bro) {
		ASTNode *it = ast->nodes + c;

		sig_put(b, "(", 1);
		sig_type(ci, ast, b, c, it->type_node, it->data_type, depth + 1);
		sig_put(b, ")", 1);
	}
}

static void sig_type_node (CImport *ci, AST *ast, SigBuf *b, uint32_t at, TypeId dt, ASTNode *n, int depth)
{
	switch (n->type) {
	case NODE_TYPE_REF: case NODE_ID: sig_type_ref(ci, n, b); return;
	case NODE_TYPE_CONCRETE: sig_put(b, "T", 1); sig_num(b, dt); return;
	case NODE_TYPE_PTR:
		sig_put(b, "P", 1);
		sig_type(ci, ast, b, at, n->type_node, n->data_type, depth + 1);
		return;
	case NODE_TYPE_CONST:
		sig_put(b, "C", 1);
		sig_type(ci, ast, b, at, n->type_node, n->data_type, depth + 1);
		return;
	case NODE_TYPE_ARRAY:
		sig_put(b, "A(", 2);
		sig_expr(ci, ast, b, n->child, depth + 1);
		sig_put(b, ",", 1);
		sig_type(ci, ast, b, at, n->type_node, n->data_type, depth + 1);
		sig_put(b, ")", 1);
		return;
	case NODE_TYPE_SLICE:
		sig_put(b, "S(", 2);
		sig_type(ci, ast, b, at, n->type_node, n->data_type, depth + 1);
		sig_put(b, ")", 1);
		return;
	case NODE_TYPE_FN: sig_type_fn(ci, ast, b, n, depth); return;
	default:
		sig_put(b, "T", 1);
		sig_num(b, dt);
		return;
	}
}

static void sig_type (CImport *ci, AST *ast, SigBuf *b, uint32_t owner, uint16_t tn, TypeId dt, int depth)
{
	if (depth > 32) {
		sig_put(b, "!", 1);
		return;
	}
	if (tn == NO_TYPE_NODE) {
		sig_put(b, "T", 1);
		sig_num(b, dt);
		return;
	}
	uint32_t at = owner + tn;

	if (at >= ast->count) {
		sig_put(b, "?", 1);
		return;
	}
	sig_type_node(ci, ast, b, at, dt, ast->nodes + at, depth);
}

static void sig_field (CImport *ci, AST *ast, SigBuf *b, ASTNode *f, int depth)
{
	sig_put(b, "f", 1);
	sig_str(b, f->str, f->len);
	sig_num(b, f->flags & NODE_FLAG_BITFIELD);
	sig_num(b, f->sym);
	sig_type(ci, ast, b, (uint32_t)(f - ast->nodes), f->type_node, f->data_type, depth + 1);
}

static void sig_aggregate (CImport *ci, AST *ast, SigBuf *b, ASTNode *n, int depth)
{
	sig_put(b, "R", 1);
	sig_num(b, n->flags & (NODE_FLAG_UNION | NODE_FLAG_PACKED));
	for (uint32_t c = n->child; c != NO_NODE; c = ast->nodes[c].next_bro) {
		ASTNode *m = ast->nodes + c;

		if (m->type == NODE_FIELD_DEC) sig_field(ci, ast, b, m, depth);
		else if (m->type == NODE_STRUCT_DEC) sig_aggregate(ci, ast, b, m, depth + 1);
	}
}

static void sig_enum (CImport *ci, AST *ast, SigBuf *b, ASTNode *n, int depth)
{
	sig_put(b, "E", 1);
	sig_type(ci, ast, b, (uint32_t)(n - ast->nodes), n->type_node, n->data_type, depth + 1);
	for (uint32_t c = n->child; c != NO_NODE; c = ast->nodes[c].next_bro) {
		ASTNode *v = ast->nodes + c;

		sig_put(b, "v", 1);
		sig_str(b, v->str, v->len);
		sig_expr(ci, ast, b, v->child, depth + 1);
	}
}

static void sig_layout (CImport *ci, SigBuf *b, uint32_t node)
{
	for (uint32_t i = 0; i < ci->layout_count; i++) {
		CImportLayout *l = ci->layouts + i;

		if (l->node != node) continue;
		sig_put(b, "L", 1);
		sig_num(b, l->size);
		sig_num(b, l->align);
		for (uint16_t k = 0; k < l->field_count; k++)
			sig_num(b, l->fields[k].offset);
		return;
	}
}

char *cimp_decl_sig (CImport *ci, Arena *a, AST *ast, uint32_t node, uint16_t *out_len)
{
	SigBuf b = { a, NULL, 0, 0 };
	ASTNode *n = ast->nodes + node;

	if (n->type == NODE_STRUCT_DEC || n->type == NODE_CLASS_DEC) {
		sig_aggregate(ci, ast, &b, n, 0);
		sig_layout(ci, &b, node);
	} else if (n->type == NODE_ENUM_DEC)
		sig_enum(ci, ast, &b, n, 0);
	else if (n->type == NODE_TYPE_DEC || n->type == NODE_NEWTYPE_DEC) {
		sig_put(&b, "A", 1);
		sig_type(ci, ast, &b, node, n->type_node, n->data_type, 0);
	}
	if (!b.data) sig_put(&b, "", 0);
	if (out_len) *out_len = (uint16_t)b.len;
	return b.data;
}

CImportKey *cimp_key_find (CImport *ci, const char *key, uint16_t len)
{
	for (uint32_t i = 0; i < ci->ckey_count; i++) {
		CImportKey *k = ci->ckeys + i;

		if (k->key_len == len && memcmp(k->key, key, len) == 0) return k;
	}
	return NULL;
}

CImportKey *cimp_key_for_node (CImport *ci, uint32_t node)
{
	for (uint32_t i = 0; i < ci->node_key_count; i++) {
		CImportNodeKey *nk = ci->node_keys + i;

		if (nk->node == node && nk->key_idx < ci->ckey_count)
			return ci->ckeys + nk->key_idx;
	}
	return NULL;
}

static uint32_t ckey_get_or_add (CImport *ci, Arena *a, uint32_t node, const char *key, uint16_t key_len)
{
	CImportKey *found = cimp_key_find(ci, key, key_len);

	if (found) return (uint32_t)(found - ci->ckeys);
	if (ci->ckey_count >= ci->ckey_cap) {
		uint32_t old = ci->ckey_cap;
		uint32_t cap = old ? old << 1 : 16;

		ci->ckeys = arena_realloc(a, ci->ckeys, sizeof(CImportKey) * old, sizeof(CImportKey) * cap);
		ci->ckey_cap = cap;
	}
	uint32_t idx = ci->ckey_count++;
	CImportKey *k = ci->ckeys + idx;

	memset(k, 0, sizeof(*k));
	k->key = cimp_copy(a, key, key_len);
	k->key_len = key_len;
	k->node = node;
	return idx;
}

static void node_key_add (CImport *ci, Arena *a, uint32_t node, const char *sym, uint16_t sym_len, uint32_t idx)
{
	if (ci->node_key_count >= ci->node_key_cap) {
		uint32_t old = ci->node_key_cap;
		uint32_t cap = old ? old << 1 : 16;

		ci->node_keys = arena_realloc(a, ci->node_keys, sizeof(CImportNodeKey) * old, sizeof(CImportNodeKey) * cap);
		ci->node_key_cap = cap;
	}
	CImportNodeKey *nk = ci->node_keys + ci->node_key_count++;

	nk->node = node;
	nk->sym = cimp_copy(a, sym, sym_len);
	nk->sym_len = sym_len;
	nk->key_idx = idx;
}

uint32_t cimp_key_register (CImport *ci, Arena *a, uint32_t node, const char *sym, uint16_t sym_len, const char *key, uint16_t key_len)
{
	uint32_t idx = ckey_get_or_add(ci, a, node, key, key_len);

	node_key_add(ci, a, node, sym, sym_len, idx);
	return idx;
}

int cimp_key_set_sig (CImport *ci, Arena *a, uint32_t key_idx, const char *sig, uint16_t sig_len)
{
	if (key_idx >= ci->ckey_count) return 0;
	CImportKey *k = ci->ckeys + key_idx;

	if (k->sig) {
		if (k->sig_len == sig_len && memcmp(k->sig, sig, sig_len) == 0)
			return 1;
		return 0;
	}
	k->sig = cimp_copy(a, sig, sig_len);
	k->sig_len = sig_len;
	return 1;
}
