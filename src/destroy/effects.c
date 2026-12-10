#include "destroy/destroy.h"
#include "ir/internal.h"

#include <string.h>

uint32_t class_destroy_sym (Destroyer *d, TypeId cls)
{
	AST *ast = d->ir->ast;

	if (cls >= type_count || type_kind(cls) != TK_CLASS) return NO_SYMBOL;
	uint32_t decl = types[cls].decl;
	if (decl >= ast->count) return NO_SYMBOL;
	for (uint32_t m = ast->nodes[decl].child; m != NO_NODE; m = ast->nodes[m].next_bro) {
		ASTNode *fn = ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_DESTROY)
				&& fn->sym != NO_SYMBOL)
			return fn->sym;
	}
	return NO_SYMBOL;
}

static void set_self_effect (Destroyer *d, IRFn *fn, ASTNode *n)
{
	AST *ast = d->ir->ast;

	if (n->child == NO_NODE) return;
	uint32_t first = ast->nodes[n->child].child;
	int has_self = first != NO_NODE && (ast->nodes[first].flags & NODE_FLAG_SELF);

	if (!has_self && !(n->flags & NODE_FLAG_DESTROY)) return;
	uint32_t slot = 0;
	fn->effect_count = 1;
	if (has_self) {
		uint32_t ret = ast->nodes[n->child].next_bro;

		slot = (uint32_t)fn_uses_sret(d->ir, ret);
		if (slot >= fn->param_count) return;
		fn->effect_count = fn->param_count;
	}
	fn->param_effects = arena_alloc(d->ir->arena, fn->effect_count);
	memset(fn->param_effects, IR_EFFECT_ESCAPE, fn->effect_count);
	fn->has_effects = 1;
	if (n->flags & NODE_FLAG_INIT) {
		fn->destroy_sym = class_destroy_sym(d, d->sema->table.symbols[n->sym].owner);
		fn->param_effects[slot] = fn->destroy_sym == NO_SYMBOL
				? IR_EFFECT_NONE : IR_EFFECT_REINIT;
	} else if (n->flags & NODE_FLAG_DESTROY) {
		fn->param_effects[slot] = IR_EFFECT_DROPPED;
	} else {
		fn->param_effects[slot] = IR_EFFECT_NONE;
	}
}

static IfaceFx *find_iface (Sema *s, uint32_t node)
{
	for (uint32_t i = 0; i < s->iface_fx_count; i++)
		if (s->iface_fx[i].node == node) return s->iface_fx + i;
	return NULL;
}

static uint8_t fx_default (TypeId t)
{
	TypeKind k = type_kind(t);

	if (k == TK_PTR || k == TK_SLICE || k == TK_ARRAY) return IR_EFFECT_ESCAPE;
	return IR_EFFECT_NONE;
}

static uint8_t fx_param_effect (IfaceFx *fx, ASTNode *pn, int vararg)
{
	for (uint16_t i = 0; i < fx->param_count; i++)
		if (fx->params[i].len == pn->len && pn->str
				&& memcmp(fx->params[i].name, pn->str, pn->len) == 0)
			return fx->params[i].effect;
	if (vararg && fx->has_vararg) return fx->vararg;
	return fx_default(pn->data_type);
}

static void apply_iface (Destroyer *d, IRFn *fn, ASTNode *n)
{
	IfaceFx *fx = find_iface(d->sema, fn->decl);
	IR *ir = d->ir;

	if (!fx || fx->unknown) return;
	ASTNode *args = ir->ast->nodes + n->child;
	uint32_t slot = (uint32_t)fn_uses_sret(ir, args->next_bro);
	int typed = (args->flags & NODE_FLAG_VARARG_TYPED) != 0;
	uint32_t count = fn->param_count;
	uint8_t *eff = arena_alloc(ir->arena, count ? count : 1);

	for (uint32_t i = 0; i < count; i++) eff[i] = IR_EFFECT_NONE;
	for (uint32_t p = args->child; p != NO_NODE; p = ir->ast->nodes[p].next_bro) {
		ASTNode *pn = ir->ast->nodes + p;
		int vararg = typed && pn->next_bro == NO_NODE;

		if (slot < count) eff[slot] = fx_param_effect(fx, pn, vararg);
		slot += struct_eightbytes(pn->data_type) ? struct_eightbytes(pn->data_type)
				: 1u + (uint32_t)type_dyn_rank(pn->data_type);
	}
	fn->param_effects = eff;
	fn->effect_count = count;
	fn->has_effects = 1;
	if (fx->ret_count > 1) {
		fn->ret_effects = arena_alloc(ir->arena, fx->ret_count);
		memcpy(fn->ret_effects, fx->ret, fx->ret_count);
		fn->ret_count = fx->ret_count;
	}
	if (fx->ret_count) fn->ret_effect = fx->ret[0];
	if (!fx->has_vararg) return;
	fn->vararg_effect = fx->vararg;
	fn->has_vararg_effect = 1;
}

enum {
	C_FX_NONE = 0,
	C_FX_FREE,
	C_FX_ALLOC,
	C_FX_REALLOC,
	C_FX_RETAIN
};

typedef struct CFx {
	const char *name;
	uint8_t kind;
} CFx;

static const CFx c_fx[] = {
	{ "free", C_FX_FREE }, { "fclose", C_FX_FREE },
	{ "malloc", C_FX_ALLOC }, { "calloc", C_FX_ALLOC },
	{ "realloc", C_FX_REALLOC }, { "strtok", C_FX_RETAIN },
	{ "abort", C_FX_NONE }, { "abs", C_FX_NONE }, { "atoi", C_FX_NONE },
	{ "atol", C_FX_NONE }, { "bsearch", C_FX_NONE }, { "clock", C_FX_NONE },
	{ "close", C_FX_NONE }, { "__errno_location", C_FX_NONE },
	{ "exit", C_FX_NONE }, { "feof", C_FX_NONE }, { "fflush", C_FX_NONE },
	{ "fgets", C_FX_NONE }, { "fopen", C_FX_NONE }, { "fprintf", C_FX_NONE },
	{ "fputs", C_FX_NONE }, { "fread", C_FX_NONE }, { "fscanf", C_FX_NONE },
	{ "fseek", C_FX_NONE }, { "ftell", C_FX_NONE }, { "fwrite", C_FX_NONE },
	{ "getchar", C_FX_NONE }, { "getenv", C_FX_NONE },
	{ "gettimeofday", C_FX_NONE }, { "isalnum", C_FX_NONE },
	{ "isalpha", C_FX_NONE }, { "isblank", C_FX_NONE },
	{ "iscntrl", C_FX_NONE }, { "isdigit", C_FX_NONE }, { "isgraph", C_FX_NONE },
	{ "islower", C_FX_NONE }, { "isprint", C_FX_NONE }, { "ispunct", C_FX_NONE },
	{ "isspace", C_FX_NONE }, { "isupper", C_FX_NONE }, { "isxdigit", C_FX_NONE },
	{ "labs", C_FX_NONE }, { "llabs", C_FX_NONE }, { "memchr", C_FX_NONE },
	{ "memcmp", C_FX_NONE }, { "memcpy", C_FX_NONE }, { "memmove", C_FX_NONE },
	{ "memset", C_FX_NONE }, { "mktime", C_FX_NONE }, { "nanosleep", C_FX_NONE },
	{ "open", C_FX_NONE }, { "perror", C_FX_NONE }, { "printf", C_FX_NONE },
	{ "putchar", C_FX_NONE }, { "puts", C_FX_NONE }, { "qsort", C_FX_NONE },
	{ "rand", C_FX_NONE }, { "read", C_FX_NONE }, { "rewind", C_FX_NONE },
	{ "scanf", C_FX_NONE }, { "sleep", C_FX_NONE }, { "snprintf", C_FX_NONE },
	{ "sprintf", C_FX_NONE }, { "srand", C_FX_NONE }, { "sscanf", C_FX_NONE },
	{ "strcat", C_FX_NONE }, { "strchr", C_FX_NONE }, { "strcmp", C_FX_NONE },
	{ "strcpy", C_FX_NONE }, { "strerror", C_FX_NONE }, { "strftime", C_FX_NONE },
	{ "strlen", C_FX_NONE }, { "strncat", C_FX_NONE }, { "strncmp", C_FX_NONE },
	{ "strncpy", C_FX_NONE }, { "strrchr", C_FX_NONE }, { "strstr", C_FX_NONE },
	{ "strtol", C_FX_NONE }, { "strtoll", C_FX_NONE }, { "strtoul", C_FX_NONE },
	{ "strtoull", C_FX_NONE }, { "system", C_FX_NONE }, { "time", C_FX_NONE },
	{ "tolower", C_FX_NONE }, { "toupper", C_FX_NONE }, { "write", C_FX_NONE }
};

static uint8_t c_fx_kind (const char *sym)
{
	for (uint32_t i = 0; i < sizeof(c_fx) / sizeof(c_fx[0]); i++)
		if (strcmp(c_fx[i].name, sym) == 0) return c_fx[i].kind;
	return 0xFF;
}

static int c_fx_apply (IR *ir, IRFn *fn)
{
	if (!fn->is_extern || !fn->sym) return 0;
	uint8_t kind = c_fx_kind(fn->sym);

	if (kind == 0xFF) return 0;
	fn->has_effects = 1;
	fn->effect_count = fn->param_count;
	fn->param_effects = arena_alloc(ir->arena, fn->effect_count ? fn->effect_count : 1);
	for (uint32_t i = 0; i < fn->effect_count; i++)
		fn->param_effects[i] = IR_EFFECT_NONE;
	if (fn->effect_count && (kind == C_FX_FREE || kind == C_FX_REALLOC))
		fn->param_effects[0] = IR_EFFECT_FREED;
	if (fn->effect_count && kind == C_FX_RETAIN)
		fn->param_effects[0] = IR_EFFECT_ESCAPE;
	fn->ret_effect = kind == C_FX_ALLOC || kind == C_FX_REALLOC
			? IR_RET_FREE : IR_RET_NONE;
	fn->vararg_effect = IR_EFFECT_NONE;
	fn->has_vararg_effect = 1;
	return 1;
}

void compute_effects (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (c_fx_apply(ir, fn)) continue;
		if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) continue;
		ASTNode *n = ir->ast->nodes + fn->decl;

		if (n->type == NODE_FN_DEC && (n->flags & NODE_FLAG_METHOD))
			set_self_effect(d, fn, n);
		if (n->flags & NODE_FLAG_IMPORTED)
			apply_iface(d, fn, n);
	}
}

static int summarizable (Destroyer *d, uint32_t f)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + f;
	ASTNode *n;

	if (fn->is_extern || f == ir->init_fn || f == ir->destroy_fn) return 0;
	if (fn->count < 2 || fn->decl == NO_NODE || fn->decl >= ir->ast->count) return 0;
	n = ir->ast->nodes + fn->decl;
	if (n->type != NODE_FN_DEC || (n->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
		return 0;
	for (uint32_t i = 0; i < ir->defer_count; i++)
		if (ir->defers[i].fn == f) return 0;
	return 1;
}

void summarize_effects (Destroyer *d)
{
	uint32_t rounds = d->ir->fn_count + 2;

	compute_effects(d);
	alloc_ident_table(d);
	for (uint32_t r = 0; r < rounds; r++) {
		int changed = 0;

		d->ident_count = 0;
		d->insert_count = 0;
		for (uint32_t f = 0; f < d->ir->fn_count; f++)
			if (summarizable(d, f)) changed |= analyze_summary(d, f);
		if (!changed) break;
	}
	d->ident_count = 0;
	d->insert_count = 0;
}
