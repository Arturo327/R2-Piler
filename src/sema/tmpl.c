#include "sema/common.h"
#include "sema/expr_internal.h"
#include "sema/tmpl.h"

#include <stdio.h>
#include <string.h>

#include "mangle/mangle.h"
#include "mangle/signature.h"

void init_tmpl_state (Sema *s)
{
	s->tmpl_infos = NULL;
	s->tmpl_info_count = 0;
	s->tmpl_info_cap = 0;
	s->instances = NULL;
	s->instance_count = 0;
	s->instance_cap = 0;
	s->tmpl_origin_mod = NO_MODULE_ID;
	s->mod_mangle = NULL;
	s->sym_floor = 0;
	s->hide_locals = 0;
	s->tmpl_frames = NULL;
	s->tmpl_frame_count = 0;
	s->tmpl_frame_cap = 0;
	s->warn_seen = NULL;
	s->warn_seen_count = 0;
	s->warn_seen_cap = 0;
}

uint32_t tmpl_param_count (Sema *s, uint32_t decl)
{
	uint32_t count = 0;
	uint32_t p = s->ast->nodes[decl].tmpl;

	while (p != NO_TMPL && p != NO_NODE) {
		count++;
		p = s->ast->nodes[p].next_bro;
	}
	return count;
}

TmplInfo *tmpl_find_info (Sema *s, uint32_t decl)
{
	for (uint32_t i = 0; i < s->tmpl_info_count; i++)
		if (s->tmpl_infos[i].decl == decl) return s->tmpl_infos + i;
	return NULL;
}

TmplInfo *tmpl_info_by_id (Sema *s, const char *mod, const char *hash)
{
	for (uint32_t i = 0; i < s->tmpl_info_count; i++) {
		TmplInfo *t = s->tmpl_infos + i;

		if (strcmp(t->origin_mod, mod) == 0 && strcmp(t->hash, hash) == 0)
			return t;
	}
	return NULL;
}

const char *tmpl_current_mod (Sema *s)
{
	if (s->mod_seen && s->mod_len) {
		const char *out;

		if (mangle_module_name(s->arena, s->mod_name, s->mod_len, &out)) return "";
		return out;
	}
	return s->mod_mangle ? s->mod_mangle : "";
}

static void tmpl_grow_infos (Sema *s)
{
	uint32_t old = s->tmpl_info_cap;
	uint32_t cap = old ? old << 1 : 8;

	s->tmpl_infos = arena_realloc(s->arena, s->tmpl_infos, sizeof(TmplInfo) * old, sizeof(TmplInfo) * cap);
	s->tmpl_info_cap = cap;
}

void tmpl_register_info (Sema *s, uint32_t decl, uint32_t module, const char *origin_mod, const char *hash, uint8_t is_method)
{
	TmplInfo *found = tmpl_find_info(s, decl);

	if (found) return;
	if (s->tmpl_info_count >= s->tmpl_info_cap) tmpl_grow_infos(s);
	TmplInfo *t = s->tmpl_infos + s->tmpl_info_count++;

	memset(t, 0, sizeof(*t));
	t->decl = decl;
	t->module = module;
	t->origin_mod = origin_mod;
	t->hash = hash;
	t->is_method = is_method;
	t->registered = 1;
}

void tmpl_attach_origin (Sema *s, uint32_t decl, const char *file, char *src)
{
	TmplInfo *t = tmpl_find_info(s, decl);

	if (!t) return;
	t->origin_file = file;
	t->origin_src = src;
}

const char *tmpl_decl_hash (Sema *s, uint32_t decl)
{
	TmplInfo *t = tmpl_find_info(s, decl);

	return t ? t->hash : "";
}

typedef struct Kbuf {
	Arena *arena;
	char *data;
	size_t len;
	size_t cap;
} Kbuf;

static void kput (Kbuf *b, const char *s, size_t n)
{
	if (b->len + n + 1 > b->cap) {
		size_t cap = b->cap ? b->cap : 64;

		while (cap < b->len + n + 1) cap <<= 1;
		b->data = b->cap ? arena_realloc(b->arena, b->data, b->cap, cap)
				: arena_alloc(b->arena, cap);
		b->cap = cap;
	}
	memcpy(b->data + b->len, s, n);
	b->len += n;
	b->data[b->len] = '\0';
}

static inline void kputc (Kbuf *b, char c)
{
	kput(b, &c, 1);
}

static void knum (Kbuf *b, uint64_t v)
{
	char digits[24];
	int n = snprintf(digits, sizeof(digits), "%llu", (unsigned long long)v);

	kput(b, digits, (size_t)n);
}

static void kstr (Kbuf *b, const char *s, uint16_t len)
{
	knum(b, len);
	kputc(b, ':');
	kput(b, s, len);
}

static void type_text_into (Sema *s, Kbuf *b, uint32_t owner, uint16_t tn, TypeId dt);

static void type_text_dim (Sema *s, Kbuf *b, uint32_t child)
{
	ASTNode *dim = child == NO_NODE ? NULL : s->ast->nodes + child;
	char digits[24];

	if (dim && (dim->type == NODE_LIT_u64 || dim->type == NODE_LIT_i64)) {
		int n = snprintf(digits, sizeof(digits), "%llu", (unsigned long long)dim->u64);

		kput(b, digits, (size_t)n);
		return;
	}
	if (dim && dim->type == NODE_ID) {
		kput(b, dim->str, dim->len);
		return;
	}
	kputc(b, '?');
}

static void type_text_compound (Sema *s, Kbuf *b, uint32_t at, ASTNode *n)
{
	if (n->type == NODE_TYPE_PTR || n->type == NODE_TYPE_CONST) {
		const char *prefix = n->type == NODE_TYPE_PTR ? "ptr " : "const ";

		kput(b, prefix, strlen(prefix));
		type_text_into(s, b, at, n->type_node, n->data_type);
		return;
	}
	type_text_into(s, b, at, n->type_node, n->data_type);
	if (n->type == NODE_TYPE_SLICE) {
		kput(b, "[]", 2);
		return;
	}
	kputc(b, '[');
	type_text_dim(s, b, n->child);
	kputc(b, ']');
}

static void type_text_fn (Sema *s, Kbuf *b, ASTNode *n)
{
	uint32_t item = n->child;
	uint32_t count = n->sym;
	uint16_t rcount = (uint16_t)n->u64;

	kput(b, "fn(", 3);
	for (uint32_t i = 0; i < count && item != NO_NODE; i++) {
		ASTNode *it = s->ast->nodes + item;

		if (i) kput(b, ", ", 2);
		type_text_into(s, b, item, it->type_node, it->data_type);
		item = it->next_bro;
	}
	if (n->flags & NODE_FLAG_VARARG) kput(b, count ? ", ..." : "...", count ? 5 : 3);
	kputc(b, ')');
	if (rcount == 1 && item != NO_NODE) {
		ASTNode *it = s->ast->nodes + item;

		kput(b, " : ", 3);
		type_text_into(s, b, item, it->type_node, it->data_type);
	} else if (rcount > 1) {
		kput(b, " : (", 4);
		for (uint32_t i = 0; i < rcount && item != NO_NODE; i++) {
			ASTNode *it = s->ast->nodes + item;

			if (i) kput(b, ", ", 2);
			type_text_into(s, b, item, it->type_node, it->data_type);
			item = it->next_bro;
		}
		kputc(b, ')');
	}
}

static void type_text_into (Sema *s, Kbuf *b, uint32_t owner, uint16_t tn, TypeId dt)
{
	if (tn == NO_TYPE_NODE) {
		const char *name = dt == TYPE_ERROR ? "?" : type_display_name(dt);

		kput(b, name, strlen(name));
		return;
	}
	uint32_t at = owner + tn;
	ASTNode *n = s->ast->nodes + at;

	if (n->type == NODE_TYPE_REF) {
		kput(b, n->str, n->len);
		return;
	}
	if (n->type == NODE_TYPE_CONCRETE) {
		const char *name = n->data_type == TYPE_ERROR ? "?" : type_display_name(n->data_type);

		kput(b, name, strlen(name));
		return;
	}
	if (n->type == NODE_TYPE_FN) type_text_fn(s, b, n);
	else if (n->type == NODE_TYPE_PTR || n->type == NODE_TYPE_CONST
			|| n->type == NODE_TYPE_SLICE || n->type == NODE_TYPE_ARRAY)
		type_text_compound(s, b, at, n);
	else kputc(b, '?');
}

const char *tmpl_type_text (Sema *s, uint32_t owner, uint16_t tn, TypeId dt)
{
	Kbuf b = { s->arena, NULL, 0, 0 };

	type_text_into(s, &b, owner, tn, dt);
	return b.data ? b.data : "";
}

static void label_name_into (Sema *s, Kbuf *b, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;

	if ((fn->flags & NODE_FLAG_METHOD) && fn->sym != NO_SYMBOL) {
		TypeId owner = s->table.symbols[fn->sym].owner;

		if (owner && owner < type_count) {
			kput(b, types[owner].name, types[owner].len);
			kput(b, "::", 2);
		}
	}
	if (fn->flags & NODE_FLAG_INIT) kput(b, "init", 4);
	else if (fn->op != OP_NONE) {
		const char *sp = op_spelling(fn->op);

		kput(b, "op ", 3);
		kput(b, sp, strlen(sp));
	} else kput(b, fn->str ? fn->str : "?", fn->len);
}

static void label_cons_into (Kbuf *b, ASTNode *cn)
{
	if (cn->op == TMPL_CONS_CLASS) {
		kput(b, "class", 5);
		return;
	}
	if (cn->op == TMPL_CONS_INIT) {
		kput(b, "init", 4);
		return;
	}
	const char *sp = op_spelling(cn->op);

	kput(b, sp, strlen(sp));
}

static void label_tmpl_params_into (Sema *s, Kbuf *b, uint32_t first)
{
	kputc(b, '<');
	for (uint32_t p = first; p != NO_TMPL && p != NO_NODE; p = s->ast->nodes[p].next_bro) {
		ASTNode *pn = s->ast->nodes + p;

		if (p != first) kput(b, "; ", 2);
		kput(b, pn->str, pn->len);
		if (pn->child != NO_NODE) kput(b, ": ", 2);
		for (uint32_t c = pn->child; c != NO_NODE; c = s->ast->nodes[c].next_bro) {
			ASTNode *cn = s->ast->nodes + c;

			if (c != pn->child) kput(b, ", ", 2);
			label_cons_into(b, cn);
		}
	}
	kputc(b, '>');
}

static void label_ret_into (Sema *s, Kbuf *b, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;
	ASTNode *args = s->ast->nodes + fn->child;
	ASTNode *ret = s->ast->nodes + args->next_bro;

	if (ret->type_node == NO_TYPE_NODE && ret->data_type == TYPE_VOID
			&& ret->child == NO_NODE) return;
	kput(b, " : ", 3);
	if (ret->child == NO_NODE) {
		type_text_into(s, b, args->next_bro, ret->type_node, ret->data_type);
		return;
	}
	kputc(b, '(');
	int rfirst = 1;

	for (uint32_t item = ret->child; item != NO_NODE;
			item = s->ast->nodes[item].next_bro) {
		ASTNode *it = s->ast->nodes + item;

		if (!rfirst) kput(b, ", ", 2);
		rfirst = 0;
		type_text_into(s, b, item, it->type_node, it->data_type);
	}
	kputc(b, ')');
}

static void label_params_into (Sema *s, Kbuf *b, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;
	ASTNode *args = s->ast->nodes + fn->child;
	int first = 1;

	kputc(b, '(');
	for (uint32_t p = args->child; p != NO_NODE; p = s->ast->nodes[p].next_bro) {
		ASTNode *pn = s->ast->nodes + p;

		if (pn->flags & NODE_FLAG_SELF) continue;
		if (!first) kput(b, ", ", 2);
		first = 0;
		type_text_into(s, b, p, pn->type_node, pn->data_type);
	}
	if ((args->flags & NODE_FLAG_VARARG) || (args->flags & NODE_FLAG_VARARG_TYPED)) {
		if (!first) kput(b, ", ", 2);
		kput(b, "...", 3);
	}
	kputc(b, ')');
	label_ret_into(s, b, decl);
}

char *tmpl_decl_label (Sema *s, uint32_t decl)
{
	Kbuf b = { s->arena, NULL, 0, 0 };
	ASTNode *fn = s->ast->nodes + decl;

	label_name_into(s, &b, decl);
	if (fn->tmpl != NO_TMPL) label_tmpl_params_into(s, &b, fn->tmpl);
	label_params_into(s, &b, decl);
	return b.data;
}

static int tmpl_param_index (Sema *s, uint32_t decl, const char *str, uint16_t len)
{
	uint32_t p = s->ast->nodes[decl].tmpl;
	int idx = 0;

	while (p != NO_TMPL && p != NO_NODE) {
		ASTNode *n = s->ast->nodes + p;

		if (n->len == len && memcmp(n->str, str, len) == 0) return idx;
		idx++;
		p = n->next_bro;
	}
	return -1;
}

static void expr_key (Sema *s, Kbuf *b, uint32_t idx);

static uint32_t spec_owner (Sema *s, uint32_t owner, uint16_t tn, uint32_t *ref_idx, ASTNode **ref_out)
{
	uint32_t at = owner + tn;

	*ref_idx = at;
	*ref_out = s->ast->nodes + at;
	return at;
}

static int type_has_tmpl (Sema *s, uint32_t decl, uint32_t owner, uint16_t tn, TypeId dt);

static int ref_has_tmpl (Sema *s, uint32_t decl, uint32_t ref_idx, ASTNode *ref)
{
	if (ref->type == NODE_TYPE_REF)
		return tmpl_param_index(s, decl, ref->str, ref->len) >= 0;
	if (ref->type == NODE_TYPE_CONCRETE) return 0;
	if (ref->type == NODE_TYPE_ARRAY || ref->type == NODE_TYPE_SLICE
			|| ref->type == NODE_TYPE_PTR || ref->type == NODE_TYPE_CONST) {
		if (ref->type_node != NO_TYPE_NODE
				&& type_has_tmpl(s, decl, ref_idx, ref->type_node, ref->data_type))
			return 1;
		return 0;
	}
	if (ref->type == NODE_TYPE_FN) {
		for (uint32_t c = ref->child; c != NO_NODE; c = s->ast->nodes[c].next_bro) {
			ASTNode *it = s->ast->nodes + c;

			if (it->type_node != NO_TYPE_NODE
					&& type_has_tmpl(s, decl, c, it->type_node, it->data_type))
				return 1;
		}
	}
	return 0;
}

static int type_has_tmpl (Sema *s, uint32_t decl, uint32_t owner, uint16_t tn, TypeId dt)
{
	(void)dt;
	if (tn == NO_TYPE_NODE) return 0;
	uint32_t ref_idx;
	ASTNode *ref;

	spec_owner(s, owner, tn, &ref_idx, &ref);
	return ref_has_tmpl(s, decl, ref_idx, ref);
}

static void type_key (Sema *s, Kbuf *b, uint32_t decl, uint32_t owner, uint16_t tn, TypeId dt);

static void type_key_basic (Sema *s, Kbuf *b, uint32_t decl, ASTNode *ref)
{
	if (ref->type == NODE_TYPE_CONCRETE) {
		kputc(b, 'b');
		knum(b, type_canon(ref->data_type));
		return;
	}
	int pi = tmpl_param_index(s, decl, ref->str, ref->len);

	if (pi >= 0) {
		kputc(b, 't');
		knum(b, (uint64_t)pi);
		return;
	}
	TypeId id = sema_lookup_type(s, ref->str, ref->len, 0);

	if (id != TYPE_ERROR) {
		kputc(b, 'b');
		knum(b, type_canon(id));
		return;
	}
	kputc(b, 'n');
	kstr(b, ref->str, ref->len);
}

static void type_key_compound (Sema *s, Kbuf *b, uint32_t decl, uint32_t ref_idx, ASTNode *ref)
{
	char tag = ref->type == NODE_TYPE_PTR ? 'p' : ref->type == NODE_TYPE_CONST ? 'k' : ref->type == NODE_TYPE_ARRAY ? 'a' : 's';

	kputc(b, tag);
	kputc(b, '(');
	if (ref->type == NODE_TYPE_ARRAY) {
		uint64_t dim;
		int folded = dim_value(s, ref->child, &dim);

		if (folded) {
			kputc(b, 'i');
			knum(b, dim);
		} else expr_key(s, b, ref->child);
		kputc(b, ',');
	}
	type_key(s, b, decl, ref_idx, ref->type_node, ref->data_type);
	kputc(b, ')');
}

static void type_key_fn (Sema *s, Kbuf *b, uint32_t decl, ASTNode *ref)
{
	uint32_t item = ref->child;
	uint32_t count = ref->sym;
	uint16_t rcount = (uint16_t)ref->u64;

	kputc(b, 'f');
	knum(b, count);
	knum(b, rcount);
	if (ref->flags & NODE_FLAG_VARARG) kputc(b, 'v');
	for (uint32_t i = 0; item != NO_NODE && i < count + rcount; i++) {
		ASTNode *it = s->ast->nodes + item;
		type_key(s, b, decl, item, it->type_node, it->data_type);
		kputc(b, ';');
		item = it->next_bro;
	}
	kputc(b, ')');
}

static void type_key (Sema *s, Kbuf *b, uint32_t decl, uint32_t owner, uint16_t tn, TypeId dt)
{
	if (tn == NO_TYPE_NODE) {
		if (dt == TYPE_ERROR) kputc(b, '?');
		else {
			kputc(b, 'b');
			knum(b, dt);
		}
		return;
	}
	uint32_t ref_idx;
	ASTNode *ref;

	spec_owner(s, owner, tn, &ref_idx, &ref);
	switch (ref->type) {
	case NODE_TYPE_REF: case NODE_TYPE_CONCRETE: type_key_basic(s, b, decl, ref); return;
	case NODE_TYPE_PTR: case NODE_TYPE_CONST: case NODE_TYPE_ARRAY: case NODE_TYPE_SLICE: type_key_compound(s, b, decl, ref_idx, ref); return;
	case NODE_TYPE_FN: type_key_fn(s, b, decl, ref); return;
	default: kputc(b, '?'); return;
	}
}

static void expr_key (Sema *s, Kbuf *b, uint32_t idx)
{
	ASTNode *n = s->ast->nodes + idx;

	switch (n->type)
	{
	case NODE_LIT_i64: case NODE_LIT_u64:
		kputc(b, 'i'); knum(b, n->u64); return;
	case NODE_LIT_CHAR:
		kputc(b, 'c'); knum(b, (uint8_t)n->chr); return;
	case NODE_ID:
		kputc(b, 'n'); kstr(b, n->str, n->len); return;
	default:
		kputc(b, '('); knum(b, n->type); kputc(b, ',');
		for (uint32_t c = n->child; c != NO_NODE; c = s->ast->nodes[c].next_bro) {
			expr_key(s, b, c);
			kputc(b, ',');
		}
		kputc(b, ')');
		return;
	}
}

static void params_sig_key (Sema *s, Kbuf *b, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;
	uint32_t args = fn->child;
	uint32_t pc = 0;
	uint32_t p;

	for (p = s->ast->nodes[args].child; p != NO_NODE; p = s->ast->nodes[p].next_bro)
		pc++;
	knum(b, pc);
	for (p = s->ast->nodes[args].child; p != NO_NODE; p = s->ast->nodes[p].next_bro) {
		ASTNode *pn = s->ast->nodes + p;

		kputc(b, '(');
		if (pn->flags & NODE_FLAG_SELF) kputc(b, 's');
		if (pn->flags & NODE_FLAG_REF) kputc(b, 'r');
		if (pn->flags & NODE_FLAG_REF_LOWERED) kputc(b, 'R');
		kputc(b, '=');
		type_key(s, b, decl, p, pn->type_node, pn->data_type);
		kputc(b, ')');
	}
	if (s->ast->nodes[args].flags & NODE_FLAG_VARARG) kputc(b, 'V');
	if (s->ast->nodes[args].flags & NODE_FLAG_VARARG_TYPED) kputc(b, 'T');
}

char *tmpl_sig_key (Sema *s, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;
	Kbuf b = { s->arena, NULL, 0, 0 };

	kstr(&b, fn->str ? fn->str : "", fn->len);
	kputc(&b, 'o');
	knum(&b, fn->op);
	kputc(&b, 'f');
	knum(&b, fn->flags & (NODE_FLAG_METHOD | NODE_FLAG_INIT | NODE_FLAG_DESTROY | NODE_FLAG_PRIV));
	kputc(&b, 't');
	knum(&b, tmpl_param_count(s, decl));
	kputc(&b, 'p');
	params_sig_key(s, &b, decl);
	return b.data;
}

int tmpl_decls_equal (Sema *s, uint32_t a, uint32_t b)
{
	char *ka = tmpl_sig_key(s, a);
	char *kb = tmpl_sig_key(s, b);

	return strcmp(ka, kb) == 0;
}

static const char *hash_text (Sema *s, const char *key)
{
	uint64_t h = 1469598103934665603ull;
	size_t len = strlen(key);

	for (size_t i = 0; i < len; i++) {
		h ^= (uint8_t)key[i];
		h *= 1099511628211ull;
	}
	char *out = arena_alloc(s->arena, 17);

	snprintf(out, 17, "%016llx", (unsigned long long)h);
	return out;
}

const char *tmpl_local_hash (Sema *s, uint32_t decl)
{
	TmplInfo *t = tmpl_find_info(s, decl);
	char *key;

	if (t) return t->hash;
	key = tmpl_sig_key(s, decl);
	Kbuf b = { s->arena, NULL, 0, 0 };

	kput(&b, key, strlen(key));
	kputc(&b, '#');
	knum(&b, decl);
	return hash_text(s, b.data);
}

void tmpl_register_local (Sema *s, uint32_t decl, uint8_t is_method)
{
	if (tmpl_find_info(s, decl)) return;
	const char *hash = tmpl_local_hash(s, decl);
	const char *mod = tmpl_current_mod(s);

	tmpl_register_info(s, decl, NO_MODULE_ID, mod, hash, is_method);
}

static void tmpl_grow_instances (Sema *s)
{
	uint32_t old = s->instance_cap;
	uint32_t cap = old ? old << 1 : 16;

	s->instances = arena_realloc(s->arena, s->instances, sizeof(TmplInstance) * old, sizeof(TmplInstance) * cap);
	s->instance_cap = cap;
}

static char *dup_str (Sema *s, const char *str)
{
	size_t len = strlen(str);
	char *out = arena_alloc(s->arena, len + 1);

	memcpy(out, str, len + 1);
	return out;
}

static char *tmpl_frame_name (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs)
{
	Kbuf b = { s->arena, NULL, 0, 0 };

	label_name_into(s, &b, decl);
	kputc(&b, '<');
	for (uint16_t i = 0; i < nargs; i++) {
		const char *name = type_display_name(args[i]);

		if (i) kput(&b, ", ", 2);
		kput(&b, name, strlen(name));
	}
	kputc(&b, '>');
	if (b.len > 96) {
		b.len = 93;
		kput(&b, "...", 3);
	}
	return b.data;
}

static void tmpl_frame_grow (Sema *s)
{
	uint32_t old = s->tmpl_frame_cap;
	uint32_t cap = old ? old << 1 : 8;

	s->tmpl_frames = arena_realloc(s->arena, s->tmpl_frames, sizeof(TmplFrame) * old, sizeof(TmplFrame) * cap);
	s->tmpl_frame_cap = cap;
}

static void tmpl_frame_push (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs, uint32_t use)
{
	ASTNode *un = s->ast->nodes + (use == NO_NODE ? decl : use);

	if (s->tmpl_frame_count >= s->tmpl_frame_cap) tmpl_frame_grow(s);
	TmplFrame *f = s->tmpl_frames + s->tmpl_frame_count++;

	f->name = tmpl_frame_name(s, decl, args, nargs);
	f->file = s->err->file;
	f->src = s->err->src;
	f->loc = node_loc(un);
}

static inline void tmpl_frame_pop (Sema *s)
{
	if (s->tmpl_frame_count) s->tmpl_frame_count--;
}

static void warn_seen_grow (Sema *s)
{
	uint32_t old = s->warn_seen_cap;
	uint32_t cap = old ? old << 1 : 8;

	s->warn_seen = arena_realloc(s->arena, s->warn_seen, sizeof(WarnSeen) * old, sizeof(WarnSeen) * cap);
	s->warn_seen_cap = cap;
}

int tmpl_diag_allow (void *ctx, ErrorLevel level, const char *file, ErrorLoc loc, const char *msg)
{
	Sema *s = ctx;

	if (level != ERR_WARNING || !s->tmpl_frame_count) return 1;
	for (uint32_t i = 0; i < s->warn_seen_count; i++) {
		WarnSeen *w = s->warn_seen + i;

		if (w->line == loc.line && w->col == loc.col && w->len == loc.len && strcmp(w->file, file) == 0 && strcmp(w->msg, msg) == 0)
			return 0;
	}
	if (s->warn_seen_count >= s->warn_seen_cap) warn_seen_grow(s);
	WarnSeen *w = s->warn_seen + s->warn_seen_count++;

	w->file = dup_str(s, file ? file : "");
	w->line = loc.line;
	w->col = loc.col;
	w->len = loc.len;
	w->msg = dup_str(s, msg);
	return 1;
}

void tmpl_diag_after (void *ctx, ErrorLevel level)
{
	Sema *s = ctx;
	uint32_t total = s->tmpl_frame_count;

	if (level == ERR_NOTE || !total) return;
	uint32_t limit = total > 16 ? 16 : total;

	for (uint32_t i = 0; i < limit; i++) {
		TmplFrame *f = s->tmpl_frames + total - 1 - i;
		ErrorSrc src = { f->file, f->src };

		error_report_src(s->err, &src, ERR_NOTE, f->loc, "in instantiation of '%s' requested here", f->name);
	}
	if (total > limit) {
		TmplFrame *f = s->tmpl_frames + total - limit;
		ErrorSrc src = { f->file, f->src };

		error_report_src(s->err, &src, ERR_NOTE, f->loc, "... (%u more instantiations)", total - limit);
	}
}

TmplInstance *tmpl_find_instance (Sema *s, const char *mod, const char *hash, const char *arg_key)
{
	for (uint32_t i = 0; i < s->instance_count; i++) {
		TmplInstance *it = s->instances + i;

		if (strcmp(it->origin_mod, mod) == 0 && strcmp(it->hash, hash) == 0
				&& strcmp(it->arg_key, arg_key) == 0)
			return it;
	}
	return NULL;
}

uint32_t sema_find_symbol (Sema *s, char *name, uint16_t len)
{
	if (s->hide_locals)
		return symtab_find_hidden(&s->table, name, len, s->sym_floor);
	return symtab_find(&s->table, name, len);
}

int tmpl_decl_public (Sema *s, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;

	if (fn->flags & NODE_FLAG_METHOD) {
		if (fn->sym == NO_SYMBOL) return 0;
		TypeId owner = s->table.symbols[fn->sym].owner;
		uint32_t cdecl = class_decl_node(s, owner);

		return cdecl != NO_NODE
				&& (s->ast->nodes[cdecl].flags & NODE_FLAG_PUB)
				&& !(fn->flags & NODE_FLAG_PRIV);
	}
	return (fn->flags & NODE_FLAG_PUB) != 0;
}

void tmpl_register_import_instance (Sema *s, const char *mod, const char *hash, const char *arg_key, const char *link)
{
	if (tmpl_find_instance(s, mod, hash, arg_key)) return;
	if (s->instance_count >= s->instance_cap) tmpl_grow_instances(s);
	TmplInstance *it = s->instances + s->instance_count++;

	memset(it, 0, sizeof(*it));
	it->origin_mod = dup_str(s, mod);
	it->hash = dup_str(s, hash);
	it->arg_key = dup_str(s, arg_key);
	it->link = dup_str(s, link);
	it->decl = NO_NODE;
	it->sym = NO_SYMBOL;
	it->imported = 1;
	it->is_public = 1;
}

int tmpl_type_args_valid (Sema *s, TypeId type, uint32_t use)
{
	const char *name = NULL;

	if (type == TYPE_ERROR) return 0;
	if (type == TYPE_VOID) name = "void";
	else if (type == TYPE_ANY) name = "any";
	else if (type == TYPE_NULL) name = "NULL";
	if (!name) return 1;
	error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use), "template type argument cannot be '%s'", name);
	return 0;
}

int tmpl_resolve_explicit_args (Sema *s, uint32_t call_idx, TypeId *out, uint16_t *out_count, uint32_t *use)
{
	uint32_t first = s->ast->nodes[call_idx].tmpl;
	uint16_t count = 0;
	int bad = 0;

	if (first == NO_TMPL || first == NO_NODE) {
		*out_count = 0;
		return 1;
	}
	for (uint32_t a = first; a != NO_NODE; a = s->ast->nodes[a].next_bro)
		count++;
	if (count > 64) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + call_idx), "too many template type arguments");
		*out_count = 0;
		return 0;
	}
	uint16_t i = 0;
	for (uint32_t a = first; a != NO_NODE; a = s->ast->nodes[a].next_bro) {
		ASTNode *an = s->ast->nodes + a;
		TypeId t = resolve_type_node(s, an);

		an = s->ast->nodes + a;
		if (t == TYPE_ERROR) bad = 1;
		else if (!tmpl_type_args_valid(s, t, a)) bad = 1;
		else {
			out[i++] = type_canon(t);
			if (use && *use == NO_NODE) *use = a;
		}
	}
	*out_count = i;
	return !bad;
}

const char *tmpl_type_key_string (Sema *s, const TypeId *args, uint16_t nargs)
{
	char *key = type_args_key(s->arena, s->ast, tmpl_current_mod(s), args, nargs);

	return key;
}

typedef struct Infer {
	Sema *s;
	uint32_t decl;
	TmplBind *binds;
	uint8_t *bound;
	TypeId *lit;
	uint8_t *lit_set;
	TmplWhy *why;
	uint32_t *pn;
	uint32_t vpc;
	const TmplShape *sh;
	int skip_self;
	uint8_t *claimed;
	uint32_t pos;
} Infer;

static TypeId infer_lit_default (ASTNode *n, TypeId at, int *lit)
{
	*lit = 1;
	if (n && n->type == NODE_LIT_FLOAT) return TYPE_f64;
	if (at == TYPE_UNTYPED_INT) return TYPE_i64;
	if (at == TYPE_UNTYPED_UINT) return TYPE_u64;
	if (at == TYPE_UNTYPED_CHAR) return TYPE_i8;
	if (n && (n->type == NODE_LIT_STR || at == TYPE_STR)) return type_ptr_to(TYPE_i8);
	if (n && (n->type == NODE_LIT_NULL || at == TYPE_NULL)) return TYPE_NULL;
	*lit = 0;
	return TYPE_ERROR;
}

static int infer_bind (Infer *in, int idx, TypeId at, uint32_t expr)
{
	ASTNode *n = expr == NO_NODE ? NULL : in->s->ast->nodes + expr;
	int lit = 0;
	TypeId def = infer_lit_default(n, at, &lit);

	if (lit) {
		if (in->bound[idx]) return 1;
		if (!in->lit_set[idx]) {
			in->lit_set[idx] = 1;
			in->lit[idx] = def;
			return 1;
		}
		if (def == TYPE_ERROR || in->lit[idx] == TYPE_ERROR) return 1;
		return type_unconst_of(in->lit[idx]) == type_unconst_of(def);
	}
	if (at == TYPE_ERROR || at == TYPE_VOID) return 0;
	at = type_canon(at);
	if (!in->bound[idx]) {
		in->bound[idx] = 1;
		in->binds[idx].type = at;
		return 1;
	}
	return type_unconst_of(in->binds[idx].type) == type_unconst_of(at);
}

static int infer_pattern (Infer *in, uint32_t owner, uint16_t tn, TypeId dt, TypeId at, uint32_t expr);

static int infer_ptr_pattern (Infer *in, uint32_t ref_idx, ASTNode *ref, TypeId at, uint32_t expr)
{
	TypeId pr = type_ptr_repr(at);
	TypeId base = TYPE_ERROR;

	if (pr != TYPE_ERROR) base = types[pr].base;
	else if (type_kind(at) == TK_ARRAY || type_kind(at) == TK_SLICE) base = types[at].base;
	else if (at == TYPE_STR) base = TYPE_i8;
	if (base == TYPE_ERROR) return 0;
	return infer_pattern(in, ref_idx, ref->type_node, ref->data_type, base, expr);
}

static int infer_seq_pattern (Infer *in, uint32_t ref_idx, ASTNode *ref, TypeId at, uint32_t expr)
{
	TypeKind k = type_kind(at);

	if (k != TK_SLICE && k != TK_ARRAY) return 0;
	if (ref->type == NODE_TYPE_ARRAY && k != TK_ARRAY) return 0;
	return infer_pattern(in, ref_idx, ref->type_node, ref->data_type, types[at].base, expr);
}

static int infer_fn_pattern (Infer *in, uint32_t ref_idx, ASTNode *ref, TypeId at, uint32_t expr)
{
	TypeId ft;

	if (type_kind(at) == TK_FN) ft = at;
	else {
		TypeId pr = type_ptr_repr(at);

		if (pr == TYPE_ERROR || type_kind(types[pr].base) != TK_FN) return 0;
		ft = types[pr].base;
	}
	if (types[ft].param_count != ref->sym || types[ft].ret_count != (uint16_t)ref->u64) return 0;
	uint32_t item = ref->child;
	for (uint16_t i = 0; i < types[ft].param_count && item != NO_NODE; i++) {
		ASTNode *it = in->s->ast->nodes + item;
		if (!infer_pattern(in, item, it->type_node, it->data_type, types[ft].params[i], expr)) return 0;
		item = it->next_bro;
	}
	for (uint16_t i = 0; i < types[ft].ret_count && item != NO_NODE; i++) {
		ASTNode *it = in->s->ast->nodes + item;
		if (!infer_pattern(in, item, it->type_node, it->data_type, types[ft].rets[i], expr)) return 0;
		item = it->next_bro;
	}
	(void)ref_idx;
	return 1;
}

static int infer_pattern (Infer *in, uint32_t owner, uint16_t tn, TypeId dt, TypeId at, uint32_t expr)
{
	(void)dt;
	if (tn == NO_TYPE_NODE) return 1;
	uint32_t ref_idx = owner + tn;
	ASTNode *ref = in->s->ast->nodes + ref_idx;

	if (ref->type == NODE_TYPE_REF) {
		int pi = tmpl_param_index(in->s, in->decl, ref->str, ref->len);
		return pi < 0 ? 1 : infer_bind(in, pi, at, expr);
	}
	if (ref->type == NODE_TYPE_CONCRETE) return 1;
	if (ref->type == NODE_TYPE_CONST)
		return infer_pattern(in, ref_idx, ref->type_node, ref->data_type, type_unconst_of(at), expr);
	if (!ref_has_tmpl(in->s, in->decl, ref_idx, ref)) return 1;
	if (ref->type == NODE_TYPE_PTR) return infer_ptr_pattern(in, ref_idx, ref, at, expr);
	if (ref->type == NODE_TYPE_SLICE || ref->type == NODE_TYPE_ARRAY)
		return infer_seq_pattern(in, ref_idx, ref, at, expr);
	if (ref->type == NODE_TYPE_FN) return infer_fn_pattern(in, ref_idx, ref, at, expr);
	return 1;
}

static int tmpl_param_by_name (Sema *s, const uint32_t *pnodes, uint32_t pc, uint32_t start, const char *name, uint16_t len)
{
	for (uint32_t i = start; i < pc; i++) {
		ASTNode *n = s->ast->nodes + pnodes[i];
		if (n->len == len && memcmp(n->str, name, len) == 0) return (int)i;
	}
	return -1;
}

static uint32_t *tmpl_param_nodes (Sema *s, uint32_t decl, uint32_t *count)
{
	uint32_t args = s->ast->nodes[decl].child;
	uint32_t p = s->ast->nodes[args].child;
	uint32_t n = 0;

	for (uint32_t q = p; q != NO_NODE; q = s->ast->nodes[q].next_bro) n++;
	uint32_t *out = arena_alloc(s->arena, sizeof(uint32_t) * (n ? n : 1));
	for (uint32_t i = 0; p != NO_NODE; i++) {
		out[i] = p;
		p = s->ast->nodes[p].next_bro;
	}
	*count = n;
	return out;
}

static void infer_why_arity (Infer *in)
{
	uint32_t min = 0;
	uint32_t max = 0;

	for (uint32_t i = 0; i < in->vpc; i++) {
		if (in->skip_self && i == 0) continue;
		max++;
		if (in->s->ast->nodes[in->pn[i]].child == NO_NODE) min++;
	}
	if (!in->why) return;
	in->why->kind = TMPL_WHY_ARITY;
	in->why->min_args = min;
	in->why->max_args = max;
	in->why->got_args = in->sh->count;
}

static void infer_why_arg (Infer *in, int arg, TypeId got, uint32_t param_node)
{
	ASTNode *pn = in->s->ast->nodes + param_node;

	if (!in->why) return;
	in->why->kind = TMPL_WHY_ARG_TYPE;
	in->why->arg = arg;
	in->why->got = got;
	in->why->want_text = tmpl_type_text(in->s, param_node, pn->type_node, pn->data_type);
}

static void infer_why_named (Infer *in, int kind, const TmplArg *a, int arg)
{
	if (!in->why) return;
	in->why->kind = kind;
	in->why->arg = arg;
	in->why->name = a->name;
	in->why->name_len = a->name_len;
}

static int infer_pick_param (Infer *in, const TmplArg *a, int i)
{
	if (a->spread) {
		infer_why_named(in, TMPL_WHY_SPREAD, a, i);
		return -1;
	}
	if (a->named) {
		int pi = tmpl_param_by_name(in->s, in->pn, in->vpc, in->skip_self ? 1u : 0u, a->name, a->name_len);

		if (pi < 0) infer_why_named(in, TMPL_WHY_NAMED, a, i);
		else if (in->claimed[pi]) infer_why_named(in, TMPL_WHY_DUPLICATE, a, i);
		return pi < 0 || in->claimed[pi] ? -1 : pi;
	}
	while (in->pos < in->vpc && in->claimed[in->pos]) in->pos++;
	if (in->pos >= in->vpc) {
		infer_why_arity(in);
		return -1;
	}
	return (int)in->pos++;
}

static int infer_check_arg (Infer *in, const TmplArg *a, int i, uint32_t param_node)
{
	if (a->deferred) return 1;
	if (a->expr == NO_NODE || a->type == TYPE_ERROR) {
		infer_why_arg(in, i, a->type, param_node);
		return 0;
	}
	ASTNode *pn = in->s->ast->nodes + param_node;

	if (infer_pattern(in, param_node, pn->type_node, pn->data_type, a->type, a->expr))
		return 1;
	infer_why_arg(in, i, a->type, param_node);
	return 0;
}

static int tmpl_infer_shape (Infer *in)
{
	Sema *s = in->s;

	in->claimed = arena_alloc(s->arena, in->vpc ? in->vpc : 1);
	memset(in->claimed, 0, in->vpc);
	if (in->skip_self && in->vpc) {
		in->claimed[0] = 1;
		in->pos = 1;
	}
	for (uint32_t i = 0; i < in->sh->count; i++) {
		const TmplArg *a = in->sh->args + i;
		int pi = infer_pick_param(in, a, (int)i);

		if (pi < 0) return -1;
		in->claimed[pi] = 1;
		if (!infer_check_arg(in, a, (int)i, in->pn[pi])) return -1;
	}
	for (uint32_t i = 0; i < in->vpc; i++) {
		if (in->claimed[i] || s->ast->nodes[in->pn[i]].child != NO_NODE) continue;
		infer_why_arity(in);
		return -1;
	}
	return 1;
}

static void infer_why_missing (Infer *in, uint32_t i)
{
	if (!in->why) return;
	in->why->kind = TMPL_WHY_INFER;
	in->why->missing = (int)i;
	uint32_t p = in->s->ast->nodes[in->decl].tmpl;
	uint32_t at = 0;

	while (p != NO_TMPL && p != NO_NODE && at < i) {
		at++;
		p = in->s->ast->nodes[p].next_bro;
	}
	if (p != NO_TMPL && p != NO_NODE) {
		in->why->name = in->s->ast->nodes[p].str;
		in->why->name_len = in->s->ast->nodes[p].len;
	}
}

static int tmpl_infer_finish (Infer *in, uint32_t tpc, TypeId *out, uint16_t *out_count, int *missing)
{
	for (uint32_t i = 0; i < tpc; i++) {
		if (in->bound[i]) {
			out[i] = in->binds[i].type;
			continue;
		}
		if (!in->lit_set[i] || in->lit[i] == TYPE_ERROR) {
			*missing = (int)i;
			infer_why_missing(in, i);
			return 0;
		}
		in->bound[i] = 1;
		in->binds[i].type = type_canon(in->lit[i]);
		out[i] = in->binds[i].type;
	}
	*out_count = (uint16_t)tpc;
	return 1;
}

int tmpl_infer_args (Sema *s, uint32_t decl, const TmplShape *sh, int skip_self, const TypeId *explicit_args, uint16_t explicit_count, TypeId *out, uint16_t *out_count, int *missing, TmplWhy *why)
{
	uint32_t tpc = tmpl_param_count(s, decl);
	uint32_t vpc;

	*missing = -1;
	if (why) why->kind = TMPL_WHY_NONE;
	if (explicit_count) {
		if (explicit_count != tpc) {
			if (why) why->kind = TMPL_WHY_EXPLICIT;
			return 0;
		}
		for (uint16_t i = 0; i < tpc; i++) out[i] = explicit_args[i];
		*out_count = (uint16_t)tpc;
		return 1;
	}
	uint32_t *pn = tmpl_param_nodes(s, decl, &vpc);
	Infer in = { .s = s, .decl = decl, .why = why, .pn = pn, .vpc = vpc,
			.sh = sh, .skip_self = skip_self };

	in.binds = arena_alloc(s->arena, sizeof(TmplBind) * (tpc ? tpc : 1));
	in.bound = arena_alloc(s->arena, tpc ? tpc : 1);
	in.lit = arena_alloc(s->arena, sizeof(TypeId) * (tpc ? tpc : 1));
	in.lit_set = arena_alloc(s->arena, tpc ? tpc : 1);
	memset(in.bound, 0, tpc);
	memset(in.lit_set, 0, tpc);
	if (tmpl_infer_shape(&in) < 0) return -1;
	return tmpl_infer_finish(&in, tpc, out, out_count, missing);
}

static int cons_class_ok (Sema *s, TypeId t)
{
	TypeId cls = type_canon(type_unconst_of(t));

	(void)s;
	return type_kind(cls) == TK_CLASS;
}

static int cons_index_params_ok (Sema *s, ASTNode *fn)
{
	uint32_t args = fn->child;
	uint32_t count = 0;

	for (uint32_t p = s->ast->nodes[args].child; p != NO_NODE;
			p = s->ast->nodes[p].next_bro) {
		ASTNode *pn = s->ast->nodes + p;
		if (pn->flags & NODE_FLAG_SELF) continue;
		TypeId pt = pn->data_type;
		TypeKind k = type_kind(type_canon(type_unconst_of(pt)));
		if (pt == TYPE_ERROR) return 1;
		if (k != TK_INT && k != TK_ENUM) return 0;
		count++;
	}
	return count > 0;
}

static int cons_quality_vis (Sema *s, uint32_t method, TypeId arg)
{
	ASTNode *fn = s->ast->nodes + method;
	uint32_t sym = fn->sym;
	uint32_t args, p;
	uint32_t pcount = 0;

	if (sym == NO_SYMBOL) return 0;
	Symbol *ms = s->table.symbols + sym;
	if ((fn->flags & NODE_FLAG_PRIV) && s->curr_class != ms->owner) return 0;
	if (fn->tmpl != NO_TMPL) return 1;
	if (fn->op == OP_INDEX) return cons_index_params_ok(s, fn);
	if (fn->op == OP_NEG || fn->op == OP_NOT || fn->op == OP_BNOT
			|| fn->op == OP_INC || fn->op == OP_DEC) return 1;
	args = fn->child;
	for (p = s->ast->nodes[args].child; p != NO_NODE; p = s->ast->nodes[p].next_bro) {
		ASTNode *pn = s->ast->nodes + p;
		if (pn->flags & NODE_FLAG_SELF) continue;
		TypeId pt = pn->data_type;
		if (pt == TYPE_ERROR) return 1;
		if (type_unconst_of(pt) != type_unconst_of(arg)
				&& !sema_implicit_cast_ok(arg, pt)) return 0;
		pcount++;
	}
	return pcount > 0;
}

static int class_find_op_cons (Sema *s, TypeId cls, uint8_t op, TypeId recv, int need_operand, int *exists)
{
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) break;
		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;

			if (fn->type != NODE_FN_DEC || fn->op != op) continue;
			if (fn->sym == NO_SYMBOL) continue;
			*exists = 1;
			if (!cons_quality_vis(s, m, recv)) continue;
			if (!need_operand) return 1;
			if (s->ast->nodes[fn->child].child != NO_NODE) {
				uint32_t first = s->ast->nodes[fn->child].child;
				if (s->ast->nodes[first].next_bro != NO_NODE)
					return 1;
			}
		}
		cls = class_parent_of(cls);
	}
	return 0;
}

static uint32_t cons_zero_op_node (Sema *s, TypeId cls, uint8_t op)
{
	uint32_t best = NO_NODE;

	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = class_decl_node(s, cls);

		if (decl == NO_NODE) break;
		for (uint32_t m = s->ast->nodes[decl].child; m != NO_NODE;
				m = s->ast->nodes[m].next_bro) {
			ASTNode *fn = s->ast->nodes + m;
			uint32_t args, first, operand;
			TypeId type;

			if (fn->type != NODE_FN_DEC || fn->op != op) continue;
			if (fn->sym == NO_SYMBOL) continue;
			args = fn->child;
			first = s->ast->nodes[args].child;
			if (first == NO_NODE) continue;
			operand = s->ast->nodes[first].next_bro;
			if (operand == NO_NODE) continue;
			type = s->ast->nodes[operand].data_type;
			if (!is_integer_operand(type)) continue;
			if (type_canon(type_unconst_of(type)) == TYPE_i64) return m;
			if (best == NO_NODE) best = m;
		}
		cls = class_parent_of(cls);
	}
	return best;
}

static int cons_zero_truth_ok (Sema *s, TypeId cls)
{
	uint32_t m = cons_zero_op_node(s, cls, OP_NE);

	if (m == NO_NODE) m = cons_zero_op_node(s, cls, OP_EQ);
	if (m == NO_NODE) return 0;
	ASTNode *fn = s->ast->nodes + m;
	Symbol *ms;

	if (!(fn->flags & NODE_FLAG_PRIV)) return 1;
	ms = s->table.symbols + fn->sym;
	return s->curr_class == ms->owner;
}

static int class_op_ok (Sema *s, TypeId cls, uint8_t op, TypeId recv)
{
	int exists = 0;
	int unary = op == OP_NEG || op == OP_NOT || op == OP_BNOT
			|| op == OP_INC || op == OP_DEC;
	int operand = !unary && op != OP_INDEX;

	if (op == OP_EQ || op == OP_NE) {
		int ex_self = 0;
		if (class_find_op_cons(s, cls, op, recv, 1, &ex_self)) return 1;
		if (ex_self) return 0;
		int ex_alt = 0;
		uint8_t alt = op == OP_EQ ? OP_NE : OP_EQ;
		if (class_find_op_cons(s, cls, alt, recv, 1, &ex_alt)) return 1;
		if (ex_alt) return 0;
		return 1;
	}
	if (op == OP_SUB) {
		if (class_find_op_cons(s, cls, OP_SUB, recv, 1, &exists)) return 1;
		exists = 0;
		if (class_find_op_cons(s, cls, OP_NEG, recv, 0, &exists)) return 1;
		if (exists) return 0;
	}
	if (op == OP_NOT) {
		if (class_find_op_cons(s, cls, OP_NOT, recv, 0, &exists)) return 1;
		if (exists) return 0;
		return cons_zero_truth_ok(s, cls);
	}
	return class_find_op_cons(s, cls, op, recv, operand, &exists);
}

static int class_assign_ok (Sema *s, TypeId cls, uint8_t op, TypeId recv)
{
	if (op == OP_ASSIGN) {
		int exists = 0;
		if (class_find_op_cons(s, cls, OP_ASSIGN, recv, 1, &exists)) return 1;
		return !exists;
	}
	int exists = 0;
	if (class_find_op_cons(s, cls, op, recv, 1, &exists)) return 1;
	if (exists) return 0;
	uint8_t base = OP_NONE;
	switch (op) {
	case OP_ADD_ASSIGN: base = OP_ADD; break;
	case OP_SUB_ASSIGN: base = OP_SUB; break;
	case OP_MUL_ASSIGN: base = OP_MUL; break;
	case OP_DIV_ASSIGN: base = OP_DIV; break;
	case OP_MOD_ASSIGN: base = OP_MOD; break;
	case OP_AND_ASSIGN: base = OP_AND; break;
	case OP_OR_ASSIGN: base = OP_OR; break;
	case OP_XOR_ASSIGN: base = OP_XOR; break;
	case OP_SHL_ASSIGN: base = OP_SHL; break;
	case OP_SHR_ASSIGN: base = OP_SHR; break;
	default: return 0;
	}
	return class_op_ok(s, cls, base, recv);
}

static int scalar_index_ok (TypeId t, int is_ptr)
{
	TypeKind tk = type_kind(t);

	if (tk == TK_ARRAY || tk == TK_SLICE) return 1;
	TypeId pr = type_ptr_repr(t);

	if (!is_ptr || pr == TYPE_ERROR) return 0;
	TypeId base = type_unconst_of(types[pr].base);

	return base != TYPE_VOID && type_kind(base) != TK_FN;
}

static int scalar_op_ok (TypeId t, uint8_t op)
{
	TypeId u = type_unconst_of(type_repr(t));
	TypeKind k = type_kind(u);
	int is_int = k == TK_INT || k == TK_ENUM || k == TK_NEWTYPE;
	int is_float = k == TK_FLOAT;
	int is_ptr = type_ptr_repr(t) != TYPE_ERROR;
	int is_fn_ptr = is_ptr && type_kind(type_repr(t)) == TK_PTR
			&& type_kind(type_unconst_of(types[type_ptr_repr(t)].base)) == TK_FN;
	switch (op) {
	case OP_EQ: case OP_NE:
		return is_int || is_float || is_ptr || t == TYPE_NULL;
	case OP_LT: case OP_LE: case OP_GT: case OP_GE:
		return is_int || is_float || (is_ptr && !is_fn_ptr);
	case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV:
		return is_int || is_float;
	case OP_MOD: case OP_AND: case OP_OR: case OP_XOR:
	case OP_SHL: case OP_SHR: case OP_BNOT:
		return is_int;
	case OP_NEG:
		return is_int || is_float;
	case OP_NOT:
		return is_int || is_float || is_ptr || t == TYPE_NULL;
	case OP_SHL_ASSIGN: case OP_SHR_ASSIGN:
	case OP_MOD_ASSIGN: case OP_AND_ASSIGN: case OP_OR_ASSIGN:
	case OP_XOR_ASSIGN:
		return is_int;
	case OP_ADD_ASSIGN: case OP_SUB_ASSIGN: case OP_MUL_ASSIGN:
	case OP_DIV_ASSIGN:
		return is_int || is_float;
	case OP_ASSIGN:
		return type_kind(u) != TK_ARRAY && k != TK_VOID;
	case OP_INC: case OP_DEC:
		return is_int || is_float || (is_ptr && !is_fn_ptr);
	case OP_INDEX:
		return scalar_index_ok(t, is_ptr);
	default:
		return 0;
	}
}

static int cons_op_ok (Sema *s, TypeId t, uint8_t op)
{
	TypeId cls = type_canon(type_unconst_of(t));

	if (type_kind(cls) == TK_CLASS) {
		if (op >= OP_ASSIGN && op <= OP_SHR_ASSIGN)
			return class_assign_ok(s, cls, op, t);
		return class_op_ok(s, cls, op, t);
	}
	return scalar_op_ok(t, op);
}

static const char *cons_name (uint8_t op)
{
	if (op == TMPL_CONS_CLASS) return "class";
	if (op == TMPL_CONS_INIT) return "init";
	return op_spelling(op);
}

static int cons_ok (Sema *s, ASTNode *cn, TypeId t)
{
	if (cn->op == TMPL_CONS_CLASS) return cons_class_ok(s, t);
	if (cn->op == TMPL_CONS_INIT) {
		TypeId cls = type_canon(type_unconst_of(t));

		return type_kind(cls) == TK_CLASS && class_init_node(s, cls) != NO_NODE;
	}
	return cons_op_ok(s, t, cn->op);
}

int tmpl_check_constraints (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs, uint32_t use, int report)
{
	uint32_t p = s->ast->nodes[decl].tmpl;
	uint32_t idx = 0;
	int ok = 1;

	while (p != NO_TMPL && p != NO_NODE) {
		ASTNode *pn = s->ast->nodes + p;

		for (uint32_t c = pn->child; c != NO_NODE; c = s->ast->nodes[c].next_bro) {
			ASTNode *cn = s->ast->nodes + c;
			TypeId t = idx < nargs ? args[idx] : TYPE_ERROR;

			if (cons_ok(s, cn, t)) continue;
			ok = 0;
			if (report) error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use), "type '%s' does not satisfy constraint '%s' of template '%.*s'", type_display_name(t), cons_name(cn->op), (int)s->ast->nodes[decl].len, s->ast->nodes[decl].str);
		}
		idx++;
		p = s->ast->nodes[p].next_bro;
	}
	return ok;
}

static void cons_flush_clause (Kbuf *out, const char *type, Kbuf *names, uint32_t count)
{
	const char *middle = count > 1
		? "' does not satisfy constraints "
		: "' does not satisfy constraint ";

	if (out->len) kput(out, "; ", 2);
	kput(out, "type '", 6);
	kput(out, type, strlen(type));
	kput(out, middle, strlen(middle));
	kput(out, names->data, names->len);
}

static void cons_add_clause (Kbuf *out, const char *type, const char *name, const char **cur, Kbuf *names, uint32_t *count)
{
	if (*cur && strcmp(*cur, type) != 0) {
		cons_flush_clause(out, *cur, names, *count);
		*count = 0;
		names->len = 0;
		if (names->data) names->data[0] = '\0';
		*cur = NULL;
	}
	if (!*cur) *cur = type;
	if ((*count)++) kput(names, ", ", 2);
	kputc(names, '\'');
	kput(names, name, strlen(name));
	kputc(names, '\'');
}

char *tmpl_constraint_fail_reason (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs)
{
	Kbuf out = { s->arena, NULL, 0, 0 };
	Kbuf names = { s->arena, NULL, 0, 0 };
	uint32_t p = s->ast->nodes[decl].tmpl;
	uint32_t idx = 0;
	uint32_t count = 0;
	const char *cur = NULL;

	while (p != NO_TMPL && p != NO_NODE) {
		ASTNode *pn = s->ast->nodes + p;

		for (uint32_t c = pn->child; c != NO_NODE; c = s->ast->nodes[c].next_bro) {
			ASTNode *cn = s->ast->nodes + c;
			TypeId t = idx < nargs ? args[idx] : TYPE_ERROR;

			if (cons_ok(s, cn, t)) continue;
			cons_add_clause(&out, type_display_name(t), cons_name(cn->op), &cur, &names, &count);
		}
		idx++;
		p = s->ast->nodes[p].next_bro;
	}
	if (cur) cons_flush_clause(&out, cur, &names, count);
	return out.data;
}

typedef struct CloneCtx {
	Sema *s;
	TmplBind *binds;
	uint32_t nbind;
	uint32_t *map;
	uint32_t old_total;
	uint32_t root;
} CloneCtx;

static int clone_find_bind (CloneCtx *c, const char *str, uint16_t len)
{
	if (!str) return -1;
	for (uint32_t i = 0; i < c->nbind; i++)
		if (c->binds[i].len == len && memcmp(c->binds[i].name, str, len) == 0)
			return (int)i;
	return -1;
}

static uint32_t clone_node (CloneCtx *c, uint32_t old);

static uint32_t clone_siblings (CloneCtx *c, uint32_t first)
{
	uint32_t head = NO_NODE;
	uint32_t tail = NO_NODE;

	while (first != NO_NODE) {
		uint32_t next = c->s->ast->nodes[first].next_bro;
		uint32_t copy = clone_node(c, first);

		if (head == NO_NODE) head = copy;
		else c->s->ast->nodes[tail].next_bro = copy;
		tail = copy;
		first = next;
	}
	return head;
}

static inline uint32_t clone_u64_ref (CloneCtx *c, uint64_t v)
{
	if ((uint32_t)v == NO_NODE) return NO_NODE;
	return clone_node(c, (uint32_t)v);
}

static uint32_t clone_type_ref_node (CloneCtx *c, uint32_t old, const ASTNode *src)
{
	int bi = clone_find_bind(c, src->str, src->len);
	ASTNode nn;

	if (bi < 0) return NO_NODE;
	nn = *src;
	nn.type = NODE_TYPE_CONCRETE;
	nn.data_type = c->binds[bi].type;
	nn.child = NO_NODE;
	nn.sym = NO_SYMBOL;
	nn.next_bro = NO_NODE;
	nn.type_node = NO_TYPE_NODE;
	nn.tmpl = NO_TMPL;
	uint32_t ni = sema_new_node(c->s, &nn);

	if (old < c->old_total) c->map[old] = ni;
	return ni;
}

static void clone_attach_refs (CloneCtx *c, uint32_t old, uint32_t ni, const ASTNode *src)
{
	Sema *s = c->s;

	if (src->tmpl != NO_TMPL && !(old == c->root && src->type == NODE_FN_DEC)) {
		uint32_t nt = clone_siblings(c, src->tmpl);
		s->ast->nodes[ni].tmpl = nt;
	}
	if (src->child != NO_NODE) {
		uint32_t nc = clone_siblings(c, src->child);
		s->ast->nodes[ni].child = nc;
	}
	if (src->type_node != NO_TYPE_NODE) {
		uint32_t old_ref = old + src->type_node;
		ErrorLoc loc = node_loc(s->ast->nodes + old);
		uint32_t new_ref = clone_node(c, old_ref);

		if (new_ref < ni || new_ref - ni > UINT16_MAX) {
			error_report(s->err, ERR_ERROR, loc, "cannot clone template type");
			s->ast->nodes[ni].type_node = NO_TYPE_NODE;
		} else s->ast->nodes[ni].type_node = (uint16_t)(new_ref - ni);
	}
	if (src->type == NODE_INDEX_INIT || src->type == NODE_DEFER || src->type == NODE_RESET)
		s->ast->nodes[ni].u64 = clone_u64_ref(c, src->u64);
	else if (src->type == NODE_NEW_CTOR && (src->flags & NODE_FLAG_CUSTOM_ALLOC))
		s->ast->nodes[ni].u64 = clone_u64_ref(c, src->u64);
	else if (src->type == NODE_FN_CALL && (src->flags & NODE_FLAG_INDIRECT))
		s->ast->nodes[ni].u64 = clone_u64_ref(c, src->u64);
}

static uint32_t clone_node (CloneCtx *c, uint32_t old)
{
	if (old == NO_NODE) return NO_NODE;
	if (old < c->old_total && c->map[old] != NO_NODE) return c->map[old];
	ASTNode src = c->s->ast->nodes[old];
	ASTNode nn;
	uint32_t ni;

	if (src.type == NODE_TYPE_REF) {
		uint32_t ref = clone_type_ref_node(c, old, &src);
		if (ref != NO_NODE) return ref;
	}
	nn = src;
	nn.next_bro = NO_NODE;
	nn.child = NO_NODE;
	nn.type_node = NO_TYPE_NODE;
	nn.tmpl = NO_TMPL;
	if (src.type == NODE_FN_CALL && !(src.flags & NODE_FLAG_INDIRECT)) {
		int bi = clone_find_bind(c, src.str, src.len);
		if (bi >= 0) {
			nn.type = NODE_TMPL_CTOR;
			nn.data_type = c->binds[bi].type;
		}
	}
	ni = sema_new_node(c->s, &nn);
	if (old < c->old_total) c->map[old] = ni;
	clone_attach_refs(c, old, ni, &src);
	return ni;
}

static TmplBind *tmpl_make_binds (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs, uint32_t *out_count)
{
	uint32_t pc = tmpl_param_count(s, decl);

	*out_count = pc;
	if (pc != nargs) return NULL;
	TmplBind *b = arena_alloc(s->arena, sizeof(TmplBind) * (pc ? pc : 1));
	uint32_t p = s->ast->nodes[decl].tmpl;

	for (uint32_t i = 0; i < pc; i++) {
		ASTNode *pn = s->ast->nodes + p;

		b[i].name = pn->str;
		b[i].len = pn->len;
		b[i].type = type_canon(args[i]);
		p = pn->next_bro;
	}
	return b;
}

void sema_type_fx_add (Sema *s, const TypeFx *fx)
{
	if (s->type_fx_count >= s->type_fx_cap) {
		uint32_t old = s->type_fx_cap;
		uint32_t cap = old ? old << 1 : 8;

		s->type_fx = arena_realloc(s->arena, s->type_fx,
				sizeof(TypeFx) * old, sizeof(TypeFx) * cap);
		s->type_fx_cap = cap;
	}
	uint32_t at = s->type_fx_count;

	while (at > 0 && s->type_fx[at - 1].node > fx->node) {
		s->type_fx[at] = s->type_fx[at - 1];
		at--;
	}
	s->type_fx[at] = *fx;
	s->type_fx_count++;
}

static void clone_type_fx (Sema *s, const uint32_t *map, uint32_t old_total)
{
	uint32_t old_count = s->type_fx_count;

	for (uint32_t i = 0; i < old_count; i++) {
		TypeFx src = s->type_fx[i];

		if (src.node >= old_total) continue;
		uint32_t nn = map[src.node];

		if (nn == NO_NODE) continue;
		TypeFx nf = src;

		nf.node = nn;
		sema_type_fx_add(s, &nf);
	}
}

static uint32_t tmpl_clone_decl (Sema *s, uint32_t decl, TmplBind *binds, uint32_t nbind)
{
	uint32_t old_total = s->ast->count;
	uint32_t *map = arena_alloc(s->arena, sizeof(uint32_t) * (old_total ? old_total : 1));

	memset(map, 0xFF, sizeof(uint32_t) * (old_total ? old_total : 1));
	CloneCtx c = { s, binds, nbind, map, old_total, decl };
	uint32_t root = clone_node(&c, decl);

	clone_type_fx(s, map, old_total);
	ASTNode *nn = s->ast->nodes + root;

	nn->tmpl = NO_TMPL;
	nn->sym = NO_SYMBOL;
	nn->next_bro = NO_NODE;
	nn->flags &= (uint16_t)~(NODE_FLAG_EXPORT | NODE_FLAG_IMPORTED
			| NODE_FLAG_C_IMPORT | NODE_FLAG_INDIRECT);
	return root;
}

static const char *tmpl_class_plain_name (Sema *s, TypeId owner, uint16_t *out_len)
{
	uint32_t decl = types[owner].decl;

	for (uint32_t m = 0; m < s->module_count; m++) {
		ImportModule *mod = s->modules + m;

		for (uint16_t i = 0; i < mod->item_count; i++) {
			if (mod->items[i].node != decl) continue;
			*out_len = mod->items[i].len;
			return mod->items[i].name;
		}
	}
	*out_len = types[owner].len;
	return types[owner].name;
}

static char *tmpl_instance_link (Sema *s, uint32_t tdecl, TmplInfo *info, TypeId owner, int is_method, const char *arg_key)
{
	ASTNode *fn = s->ast->nodes + tdecl;
	MangleName m = { .mod = info->origin_mod };
	char *base;
	const char *arg_hash = hash_text(s, arg_key);

	if (is_method) {
		uint16_t clen = 0;
		const char *cname = tmpl_class_plain_name(s, owner, &clen);
		const char *mname;
		uint16_t mlen;

		if (fn->op != OP_NONE) {
			mname = op_canon(fn->op);
			mlen = (uint16_t)strlen(mname);
		} else if (fn->flags & NODE_FLAG_INIT) {
			mname = "init";
			mlen = 4;
		} else {
			mname = fn->str;
			mlen = fn->len;
		}
		m.kind = "tm";
		m.a = cname;
		m.alen = clen;
		m.b = mname;
		m.blen = mlen;
	} else {
		m.kind = "tf";
		m.a = fn->str;
		m.alen = fn->len;
	}
	base = mangle_symbol(s->arena, &m);
	size_t blen = strlen(base);
	size_t hlen = strlen(info->hash);
	size_t alen = strlen(arg_hash);
	char *out = arena_alloc(s->arena, blen + hlen + alen + 4);

	snprintf(out, blen + hlen + alen + 4, "%s_%s_%s", base, info->hash, arg_hash);
	return out;
}

static void tmpl_apply_self_return (Sema *s, uint32_t decl, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + decl;
	uint32_t args = fn->child;
	uint32_t p = s->ast->nodes[args].child;

	while (p != NO_NODE) {
		ASTNode *param = s->ast->nodes + p;

		if (param->flags & NODE_FLAG_SELF) {
			param->type_node = NO_TYPE_NODE;
			param->data_type = type_ptr_to(owner);
			break;
		}
		p = param->next_bro;
	}
	uint32_t ret = s->ast->nodes[args].next_bro;

	if (s->ast->nodes[ret].data_type != TYPE_VOID
			|| s->ast->nodes[ret].child != NO_NODE) return;
	if (!self_return_decl(s, decl, owner)) return;
	s->ast->nodes[ret].type_node = NO_TYPE_NODE;
	s->ast->nodes[ret].data_type = type_ptr_to(owner);
}

static uint32_t tmpl_declare_instance (Sema *s, uint32_t decl, TypeId owner, int is_method, const char *link)
{
	ASTNode *fn = s->ast->nodes + decl;
	(void)is_method;
	uint32_t ret = s->ast->nodes[fn->child].next_bro;
	Symbol sym = {0};

	sym.name = (char *)link;
	sym.len = (uint16_t)strlen(link);
	sym.link = link;
	sym.decl = decl;
	sym.depth = 0;
	sym.kind = SYMBOL_FN;
	sym.owner = owner;
	sym.type = s->ast->nodes[ret].data_type;
	sym.fn_type = build_fn_value(s, decl);
	sym.read = 1;
	sym.assigned = 1;
	sym.is_instance = 1;
	sym.line = fn->line;
	sym.col = fn->col;
	uint32_t sym_idx = symtab_declare(&s->table, s->arena, &sym);

	s->ast->nodes[decl].sym = sym_idx;
	return sym_idx;
}

static void tmpl_append_root (Sema *s, uint32_t node)
{
	uint32_t prev = 0;
	uint32_t at = s->ast->nodes[0].child;

	while (at != NO_NODE) {
		prev = at;
		at = s->ast->nodes[at].next_bro;
	}
	s->ast->nodes[node].next_bro = NO_NODE;
	if (prev == 0) s->ast->nodes[0].child = node;
	else s->ast->nodes[prev].next_bro = node;
}

typedef struct ErrSave {
	const char *file;
	char *src;
	char **line_starts;
	int line_count;
} ErrSave;

static void tmpl_err_push (Sema *s, TmplInfo *info, ErrSave *sv)
{
	ErrorReporter *er = s->err;

	sv->file = er->file;
	sv->src = er->src;
	sv->line_starts = er->line_starts;
	sv->line_count = er->line_count;
	if (info && info->origin_src && info->origin_file) {
		er->file = info->origin_file;
		er->src = info->origin_src;
		er->line_starts = NULL;
		er->line_count = 0;
	}
}

static void tmpl_err_pop (Sema *s, ErrSave *sv)
{
	ErrorReporter *er = s->err;

	er->file = sv->file;
	er->src = sv->src;
	er->line_starts = sv->line_starts;
	er->line_count = sv->line_count;
}

typedef struct SemaSave {
	TypeId curr_ret;
	uint32_t curr_ret_list;
	TypeId curr_class;
	uint32_t curr_fn;
	uint32_t depth;
	uint32_t loop_depth;
	uint32_t defer_loop_base;
	int in_defer;
	uint8_t too_deep;
	uint32_t expr_depth;
	uint32_t tmpl_origin_mod;
	uint32_t sym_floor;
	uint8_t hide_locals;
	uint8_t ref_arg;
	TypeId fn_expected;
	uint32_t write_root;
	uint32_t addr_operand;
	uint32_t init_node;
	uint8_t type_retry;
	uint32_t type_deferred;
	PreArg *pre_args;
	uint32_t pre_count;
	uint32_t pre_cap;
	uint8_t in_imported;
} SemaSave;

static void tmpl_sema_push (Sema *s, SemaSave *sv)
{
	sv->curr_ret = s->curr_ret;
	sv->curr_ret_list = s->curr_ret_list;
	sv->curr_class = s->curr_class;
	sv->curr_fn = s->curr_fn;
	sv->depth = s->depth;
	sv->loop_depth = s->loop_depth;
	sv->defer_loop_base = s->defer_loop_base;
	sv->in_defer = s->in_defer;
	sv->too_deep = s->too_deep;
	sv->expr_depth = s->expr_depth;
	sv->tmpl_origin_mod = s->tmpl_origin_mod;
	sv->sym_floor = s->sym_floor;
	sv->hide_locals = s->hide_locals;
	sv->ref_arg = s->ref_arg;
	sv->fn_expected = s->fn_expected;
	sv->write_root = s->write_root;
	sv->addr_operand = s->addr_operand;
	sv->init_node = s->init_node;
	sv->type_retry = s->type_retry;
	sv->type_deferred = s->type_deferred;
	sv->pre_args = s->pre_args;
	sv->pre_count = s->pre_count;
	sv->pre_cap = s->pre_cap;
	sv->in_imported = s->in_imported;
}

static void tmpl_sema_pop (Sema *s, SemaSave *sv)
{
	s->curr_ret = sv->curr_ret;
	s->curr_ret_list = sv->curr_ret_list;
	s->curr_class = sv->curr_class;
	s->curr_fn = sv->curr_fn;
	s->depth = sv->depth;
	s->loop_depth = sv->loop_depth;
	s->defer_loop_base = sv->defer_loop_base;
	s->in_defer = sv->in_defer;
	s->too_deep = sv->too_deep;
	s->expr_depth = sv->expr_depth;
	s->tmpl_origin_mod = sv->tmpl_origin_mod;
	s->sym_floor = sv->sym_floor;
	s->hide_locals = sv->hide_locals;
	s->ref_arg = sv->ref_arg;
	s->fn_expected = sv->fn_expected;
	s->write_root = sv->write_root;
	s->addr_operand = sv->addr_operand;
	s->init_node = sv->init_node;
	s->type_retry = sv->type_retry;
	s->type_deferred = sv->type_deferred;
	s->pre_args = sv->pre_args;
	s->pre_count = sv->pre_count;
	s->pre_cap = sv->pre_cap;
	s->in_imported = sv->in_imported;
}

static void tmpl_prepare_check (Sema *s, TmplInfo *info, SemaSave *sv, ErrSave *ev)
{
	tmpl_err_push(s, info, ev);
	tmpl_sema_push(s, sv);
	s->hide_locals = 1;
	s->sym_floor = s->table.count;
	s->tmpl_origin_mod = info->module;
	s->depth = sv->depth + 1;
	s->loop_depth = 0;
	s->defer_loop_base = 0;
	s->in_defer = 0;
	s->too_deep = 0;
	s->expr_depth = 0;
	s->ref_arg = 0;
	s->fn_expected = TYPE_ERROR;
	s->write_root = NO_NODE;
	s->addr_operand = 0;
	s->init_node = NO_NODE;
	s->type_retry = 0;
	s->type_deferred = 0;
	s->pre_args = NULL;
	s->pre_count = 0;
	s->pre_cap = 0;
	s->in_imported = 0;
}

static inline void tmpl_finish_check (Sema *s, SemaSave *sv, ErrSave *ev)
{
	tmpl_sema_pop(s, sv);
	tmpl_err_pop(s, ev);
}

static int tmpl_method_owner (Sema *s, uint32_t tdecl, int is_method, uint32_t *owner)
{
	uint32_t tsym;

	*owner = 0;
	if (!is_method) return 1;
	tsym = s->ast->nodes[tdecl].sym;
	if (tsym == NO_SYMBOL) return 0;
	*owner = s->table.symbols[tsym].owner;
	return 1;
}

typedef struct TmplBuild {
	Sema *s;
	TmplInfo *info;
	TmplBind *binds;
	const char *arg_key;
	uint32_t tdecl;
	uint32_t inst_idx;
	uint32_t owner;
	uint32_t bind_count;
	int is_method;
	SemaSave sv;
	ErrSave ev;
} TmplBuild;

static uint32_t tmpl_make_stub (Sema *s, uint32_t tdecl, TmplInstance *it, TmplBind *binds, uint32_t nbind, TmplInfo *info)
{
	uint32_t owner = 0;
	int is_method = info->is_method;
	const char *link = it->link;

	if (!tmpl_method_owner(s, tdecl, is_method, &owner)) return NO_NODE;
	uint32_t decl = tmpl_clone_decl(s, tdecl, binds, nbind);
	SemaSave sv;
	ErrSave ev;

	tmpl_prepare_check(s, info, &sv, &ev);
	s->curr_class = is_method ? owner : TYPE_ERROR;
	resolve_fn_types(s, decl);
	if (is_method) tmpl_apply_self_return(s, decl, owner);
	s->ast->nodes[decl].flags |= NODE_FLAG_IMPORTED;
	uint32_t sym = tmpl_declare_instance(s, decl, owner, is_method, link);
	check_fn_defaults(s, decl);
	tmpl_append_root(s, decl);
	tmpl_finish_check(s, &sv, &ev);
	TmplInstance *cur = tmpl_find_instance(s, info->origin_mod, info->hash, it->arg_key);
	if (cur) {
		cur->decl = decl;
		cur->sym = sym;
		cur->imported = 1;
		cur->generated = 0;
		cur->checking = 0;
	}
	return decl;
}

static uint32_t tmpl_open_instance (Sema *s, uint32_t tdecl, const TypeId *args, uint16_t nargs, TmplInfo *info, const char *arg_key, uint32_t use)
{
	if (s->instance_count >= 256) {
		char *name = tmpl_frame_name(s, tdecl, args, nargs);

		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use), "too many template instantiations (max 256): cannot instantiate '%s'", name);
		return NO_NODE;
	}
	if (s->instance_count >= s->instance_cap) tmpl_grow_instances(s);
	uint32_t inst_idx = s->instance_count++;
	TmplInstance *it = s->instances + inst_idx;

	memset(it, 0, sizeof(*it));
	it->origin_mod = info->origin_mod;
	it->hash = info->hash;
	it->arg_key = arg_key;
	return inst_idx;
}

static uint32_t tmpl_build_decl (TmplBuild *b)
{
	Sema *s = b->s;
	uint32_t decl = tmpl_clone_decl(s, b->tdecl, b->binds, b->bind_count);

	tmpl_prepare_check(s, b->info, &b->sv, &b->ev);
	s->curr_class = b->is_method ? b->owner : TYPE_ERROR;
	resolve_fn_types(s, decl);
	if (b->is_method) tmpl_apply_self_return(s, decl, b->owner);
	char *link = tmpl_instance_link(s, b->tdecl, b->info, b->owner, b->is_method, b->arg_key);
	TmplInstance *it = s->instances + b->inst_idx;
	it->link = link;
	it->decl = decl;
	it->generated = 1;
	it->checking = 1;
	it->is_public = (uint8_t)tmpl_decl_public(s, b->tdecl);
	it->sym = tmpl_declare_instance(s, decl, b->owner, b->is_method, link);
	return decl;
}

static uint32_t tmpl_finish_build (TmplBuild *b, uint32_t decl)
{
	Sema *s = b->s;

	if (s->ast->nodes[b->tdecl].sym != NO_SYMBOL) s->table.symbols[s->ast->nodes[b->tdecl].sym].read = 1;
	if (b->is_method) check_op_instance_types(s, decl, b->owner);
	check_fn_defaults(s, decl);
	check_fn_dec(s, decl);
	s->instances[b->inst_idx].checking = 0;
	tmpl_append_root(s, decl);
	tmpl_finish_check(s, &b->sv, &b->ev);
	return decl;
}

uint32_t tmpl_instantiate (Sema *s, uint32_t declaracion, const TypeId *args, uint16_t nargs, uint32_t use)
{
	uint32_t tdecl = declaracion;
	TmplInfo *info = tmpl_find_info(s, tdecl);

	if (!info) {
		tmpl_register_local(s, tdecl, (s->ast->nodes[tdecl].flags & NODE_FLAG_METHOD) != 0);
		info = tmpl_find_info(s, tdecl);
	}
	if (!info) return NO_NODE;
	if (tmpl_param_count(s, tdecl) != nargs) {
		error_report(s->err, ERR_ERROR, node_loc(s->ast->nodes + use), "wrong number of template type arguments for '%.*s'", (int)s->ast->nodes[tdecl].len, s->ast->nodes[tdecl].str);
		return NO_NODE;
	}
	uint32_t bind_count;
	TmplBind *binds = tmpl_make_binds(s, tdecl, args, nargs, &bind_count);
	if (!binds) return NO_NODE;
	const char *arg_key = tmpl_type_key_string(s, args, nargs);
	TmplInstance *found = tmpl_find_instance(s, info->origin_mod, info->hash, arg_key);

	if (found) {
		if (found->decl != NO_NODE) return found->decl;
		tmpl_frame_push(s, tdecl, args, nargs, use);
		uint32_t stub = tmpl_make_stub(s, tdecl, found, binds, bind_count, info);
		tmpl_frame_pop(s);
		return stub;
	}
	uint32_t inst_idx = tmpl_open_instance(s, tdecl, args, nargs, info, arg_key, use);
	if (inst_idx == NO_NODE) return NO_NODE;
	uint32_t owner = 0;
	int is_method = info->is_method;

	if (!tmpl_method_owner(s, tdecl, is_method, &owner)) return NO_NODE;
	TmplBuild b = { .s = s, .info = info, .binds = binds, .arg_key = arg_key, .tdecl = tdecl, .inst_idx = inst_idx, .owner = owner, .bind_count = bind_count, .is_method = is_method };
	tmpl_frame_push(s, tdecl, args, nargs, use);
	uint32_t decl = tmpl_build_decl(&b);
	uint32_t result = tmpl_finish_build(&b, decl);
	tmpl_frame_pop(s);
	return result;
}

static int tmpl_node_u64_ref (ASTNode *n)
{
	switch (n->type)
	{
	case NODE_INDEX_INIT: case NODE_DEFER: case NODE_RESET:
		return 1;
	case NODE_NEW_CTOR:
		return (n->flags & NODE_FLAG_CUSTOM_ALLOC) != 0;
	case NODE_FN_CALL:
		return (n->flags & NODE_FLAG_INDIRECT) != 0;
	default:
		return 0;
	}
}

static uint32_t tmpl_subtree_count (Sema *s, uint32_t root, uint32_t gen, uint32_t *marks, uint32_t *stack, uint32_t total)
{
	uint32_t sp = 0;
	uint32_t count = 0;

	if (root >= total) return 0;
	stack[sp++] = root;
	while (sp) {
		uint32_t at = stack[--sp];

		if (at >= total || marks[at] == gen) continue;
		marks[at] = gen;
		count++;
		ASTNode *n = s->ast->nodes + at;
		uint32_t kids[5];
		uint32_t kn = 0;

		if (n->child != NO_NODE) kids[kn++] = n->child;
		if (at != root && n->next_bro != NO_NODE) kids[kn++] = n->next_bro;
		if (n->tmpl != NO_TMPL) kids[kn++] = n->tmpl;
		if (n->type_node != NO_TYPE_NODE
				&& (uint64_t)at + n->type_node < total)
			kids[kn++] = at + n->type_node;
		if (tmpl_node_u64_ref(n) && (uint32_t)n->u64 != NO_NODE)
			kids[kn++] = (uint32_t)n->u64;
		for (uint32_t i = 0; i < kn; i++)
			if (kids[i] < total && marks[kids[i]] != gen)
				stack[sp++] = kids[i];
	}
	return count;
}

uint32_t tmpl_max_subtree (Sema *s)
{
	uint32_t total = s->ast->count;
	uint32_t max = 0;
	uint32_t gen = 1;

	if (!total) return 0;
	uint32_t *marks = arena_alloc(s->arena, sizeof(uint32_t) * total);
	uint32_t *stack = arena_alloc(s->arena, sizeof(uint32_t) * total);

	memset(marks, 0, sizeof(uint32_t) * total);
	for (uint32_t i = 0; i < total; i++) {
		ASTNode *n = s->ast->nodes + i;

		if (n->type != NODE_FN_DEC || n->tmpl == NO_TMPL) continue;
		if (n->flags & NODE_FLAG_IMPORTED) { /* still needs clone */ }
		gen++;
		uint32_t c = tmpl_subtree_count(s, i, gen, marks, stack, total);
		if (c > max) max = c;
	}
	return max;
}


static int tmpl_ref_name (ASTNode *n)
{
	if (n->type == NODE_ID || n->type == NODE_TYPE_REF || n->type == NODE_DOT
			|| n->type == NODE_FIELD_INIT || n->type == NODE_NAMED_ARG)
		return 1;
	return n->type == NODE_FN_CALL && !(n->flags & NODE_FLAG_INDIRECT);
}

static void tmpl_ref_add (const char **names, uint16_t *lens, uint32_t *count, const char *str, uint16_t len)
{
	if (!str || !len) return;
	for (uint32_t i = 0; i < *count; i++)
		if (lens[i] == len && memcmp(names[i], str, len) == 0) return;
	names[*count] = str;
	lens[*count] = len;
	(*count)++;
}

static void tmpl_collect_refs (Sema *s, uint32_t root, uint32_t *seen, uint32_t gen, const char **names, uint16_t *lens, uint32_t *count)
{
	uint32_t total = s->ast->count;
	uint32_t *stack = arena_alloc(s->arena, sizeof(uint32_t) * total);
	uint32_t sp = 0;

	stack[sp++] = root;
	seen[root] = gen;
	while (sp) {
		uint32_t at = stack[--sp];
		ASTNode *m = s->ast->nodes + at;

		if (tmpl_ref_name(m))
			tmpl_ref_add(names, lens, count, m->str, m->len);
		uint32_t kids[5];
		uint32_t kn = 0;

		if (m->child != NO_NODE) kids[kn++] = m->child;
		if (at != root && m->next_bro != NO_NODE)
			kids[kn++] = m->next_bro;
		if (at != root && m->tmpl != NO_TMPL && m->tmpl != NO_NODE)
			kids[kn++] = m->tmpl;
		if (m->type_node != NO_TYPE_NODE
				&& (uint64_t)at + m->type_node < total)
			kids[kn++] = (uint32_t)(at + m->type_node);
		if (tmpl_node_u64_ref(m) && (uint32_t)m->u64 != NO_NODE)
			kids[kn++] = (uint32_t)m->u64;
		for (uint32_t i = 0; i < kn; i++) {
			uint32_t v = kids[i];

			if (v < total && seen[v] != gen) {
				seen[v] = gen;
				stack[sp++] = v;
			}
		}
	}
}

static void tmpl_mark_type_used (Sema *s, TypeId t, int depth)
{
	if (depth > 12) return;
	t = type_unconst_of(t);
	if (t < TYPE_COUNT || t == TYPE_ERROR) return;
	Type *ty = types + t;
	TypeKind k = type_kind(t);

	ty->used = 1;
	if (k == TK_PTR || k == TK_ARRAY || k == TK_SLICE || k == TK_ALIAS
			|| k == TK_NEWTYPE) {
		tmpl_mark_type_used(s, ty->base, depth + 1);
		return;
	}
	if (k == TK_FN) {
		for (uint16_t i = 0; i < ty->param_count; i++)
			tmpl_mark_type_used(s, ty->params[i], depth + 1);
		for (uint16_t i = 0; i < ty->ret_count; i++)
			tmpl_mark_type_used(s, ty->rets[i], depth + 1);
		return;
	}
	if (k == TK_STRUCT || k == TK_CLASS) {
		for (uint16_t i = 0; i < ty->field_count; i++) {
			ty->fields[i].used = 1;
			tmpl_mark_type_used(s, ty->fields[i].type, depth + 1);
		}
	}
	if (k == TK_ENUM) {
		for (uint16_t i = 0; i < ty->variant_count; i++)
			ty->variants[i].used = 1;
	}
	(void)s;
}

static int tmpl_symbol_matches (Symbol *sym, const char **names, uint16_t *lens, uint32_t count)
{
	const char *name = sym->name;
	uint16_t len = sym->len;

	for (uint16_t i = 0; i + 1 < len; i++) {
		if (name[i] == ':' && name[i + 1] == ':') {
			name = name + i + 2;
			len = (uint16_t)(len - i - 2);
			break;
		}
	}
	for (uint32_t i = 0; i < count; i++)
		if (lens[i] == len && memcmp(names[i], name, len) == 0) return 1;
	return 0;
}

static void tmpl_mark_symbols (Sema *s, const char **names, uint16_t *lens, uint32_t count)
{
	for (uint32_t i = 0; i < s->table.count; i++) {
		Symbol *sym = s->table.symbols + i;

		if (sym->depth != 0 || sym->is_instance) continue;
		if (sym->decl != NO_NODE && (s->ast->nodes[sym->decl].flags & (NODE_FLAG_PUB | NODE_FLAG_EXPORT | NODE_FLAG_IMPORTED))) continue;
		if (!tmpl_symbol_matches(sym, names, lens, count)) continue;
		if (sym->kind == SYMBOL_TYPE || sym->kind == SYMBOL_ENUM) tmpl_mark_type_used(s, sym->type, 0);
		else if (sym->kind == SYMBOL_FN || sym->kind == SYMBOL_VAR) sym->read = 1;
	}
}

void tmpl_mark_refs (Sema *s)
{
	uint32_t total = s->ast->count;
	uint32_t *seen;
	const char **names;
	uint16_t *lens;
	uint32_t count = 0;
	uint32_t gen = 1;

	if (!total) return;
	seen = arena_alloc(s->arena, sizeof(uint32_t) * total);
	memset(seen, 0, sizeof(uint32_t) * total);
	names = arena_alloc(s->arena, sizeof(char *) * total);
	lens = arena_alloc(s->arena, sizeof(uint16_t) * total);
	for (uint32_t i = 0; i < total; i++) {
		ASTNode *n = s->ast->nodes + i;

		if (n->type != NODE_FN_DEC || n->tmpl == NO_TMPL || (n->flags & NODE_FLAG_IMPORTED)) continue;
		gen++;
		tmpl_collect_refs(s, i, seen, gen, names, lens, &count);
	}
	if (count) tmpl_mark_symbols(s, names, lens, count);
}

uint32_t tmpl_preview (Sema *s, uint32_t tdecl, const TypeId *args, uint16_t nargs, int *ephemeral)
{
	TmplInfo *info = tmpl_find_info(s, tdecl);

	if (ephemeral) *ephemeral = 0;
	if (!info) return NO_NODE;
	if (tmpl_param_count(s, tdecl) != nargs) return NO_NODE;
	uint32_t bind_count;
	TmplBind *binds = tmpl_make_binds(s, tdecl, args, nargs, &bind_count);

	if (!binds) return NO_NODE;
	const char *arg_key = tmpl_type_key_string(s, args, nargs);
	TmplInstance *found = tmpl_find_instance(s, info->origin_mod, info->hash, arg_key);

	if (found) {
		if (found->decl != NO_NODE) return found->decl;
		return tmpl_instantiate(s, tdecl, args, nargs, tdecl);
	}
	if (ephemeral) *ephemeral = 1;
	int is_method = info->is_method;
	uint32_t owner = 0;

	if (!tmpl_method_owner(s, tdecl, is_method, &owner)) return NO_NODE;
	uint32_t decl = tmpl_clone_decl(s, tdecl, binds, bind_count);
	SemaSave sv;
	ErrSave ev;

	tmpl_prepare_check(s, info, &sv, &ev);
	s->curr_class = is_method ? owner : TYPE_ERROR;
	resolve_fn_types(s, decl);
	if (is_method) tmpl_apply_self_return(s, decl, owner);
	tmpl_finish_check(s, &sv, &ev);
	return decl;
}

static int tmpl_validate_params (Sema *s, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;
	ASTNode *args = s->ast->nodes + fn->child;
	uint32_t p = s->ast->nodes[decl].tmpl;
	int ok = 1;

	if (args->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "templates cannot have variadic parameters");
		ok = 0;
	}
	for (uint32_t a = p; a != NO_TMPL && a != NO_NODE; a = s->ast->nodes[a].next_bro) {
		ASTNode *pa = s->ast->nodes + a;
		for (uint32_t b = s->ast->nodes[a].next_bro; b != NO_NODE; b = s->ast->nodes[b].next_bro) {
			ASTNode *pb = s->ast->nodes + b;

			if (pa->len == pb->len && memcmp(pa->str, pb->str, pa->len) == 0) {
				error_report(s->err, ERR_ERROR, node_loc(pb), "duplicate template parameter '%.*s'", (int)pb->len, pb->str);
				ok = 0;
				break;
			}
		}
	}
	return ok;
}

static int tmpl_validate_special (Sema *s, uint32_t decl, int is_method, TypeId owner)
{
	ASTNode *fn = s->ast->nodes + decl;
	int ok = 1;

	if (!is_method && fn->len == 4 && memcmp(fn->str, "main", 4) == 0) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "'main' cannot be a template");
		ok = 0;
	}
	if (fn->flags & NODE_FLAG_EXPORT) {
		error_report(s->err, ERR_ERROR, node_loc(fn), "export functions cannot be templates");
		ok = 0;
	}
	if (is_method) {
		uint32_t cdecl = class_decl_node(s, owner);
		if (cdecl != NO_NODE && (s->ast->nodes[cdecl].flags & NODE_FLAG_EXPORT)) {
			error_report(s->err, ERR_ERROR, node_loc(fn), "exported class methods cannot be templates");
			ok = 0;
		}
		if (fn->flags & NODE_FLAG_DESTROY) {
			error_report(s->err, ERR_ERROR, node_loc(fn), "a destructor cannot be a template");
			ok = 0;
		}
		if (fn->virt) {
			error_report(s->err, ERR_ERROR, node_loc(fn), "a virtual method cannot be a template");
			ok = 0;
		}
	}
	return ok;
}

int tmpl_validate_decl (Sema *s, uint32_t decl, int is_method, TypeId owner)
{
	int ok = tmpl_validate_params(s, decl);

	if (ok) ok = tmpl_validate_special(s, decl, is_method, owner);
	return ok;
}

uint32_t tmpl_declare_named (Sema *s, uint32_t decl, const char *name, uint16_t len, TypeId owner, int is_method)
{
	uint32_t sym = sema_declare_named(s, decl, name, len, SYMBOL_FN, TYPE_ERROR);
	Symbol *sy = s->table.symbols + sym;

	sy->is_template = 1;
	sy->type = TYPE_ERROR;
	sy->fn_type = TYPE_ERROR;
	sy->owner = owner;
	tmpl_register_local(s, decl, is_method != 0);
	return sym;
}

void tmpl_declare_top (Sema *s, uint32_t decl)
{
	ASTNode *fn = s->ast->nodes + decl;
	uint32_t sym;

	if (!tmpl_validate_decl(s, decl, 0, 0)) return;
	if (fn->flags & NODE_FLAG_IMPORTED) {
		TmplInfo *info = tmpl_find_info(s, decl);
		const char *mod = info ? info->origin_mod : tmpl_current_mod(s);
		const char *hash = info ? info->hash : tmpl_local_hash(s, decl);
		size_t cap = strlen(mod) + strlen(hash) + (size_t)fn->len + 32;
		char *name = arena_alloc(s->arena, cap);
		int n = snprintf(name, cap, "_r2_pt_%s_%s_%u%.*s", mod, hash, (unsigned)fn->len, (int)fn->len, fn->str);
		sym = tmpl_declare_named(s, decl, name, (uint16_t)n, 0, 0);
	} else {
		sym = tmpl_declare_named(s, decl, fn->str, fn->len, 0, 0);
	}
	(void)sym;
}

