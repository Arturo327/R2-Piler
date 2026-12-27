#include <stdio.h>
#include "destroy/destroy.h"


static const char *ident_kind (const Ident *id)
{
	switch (id->kind)
	{
	case IDENT_STACK: return "stack";
	case IDENT_GLOBAL: return "global";
	case IDENT_PARAM: return "param";
	default: return "heap";
	}
}

static void ident_action (const Ident *id, char *out, size_t cap)
{
	const char *kind = ident_kind(id);

	if (id->escaped) snprintf(out, cap, "%s escaped", kind);
	else if (id->released) snprintf(out, cap, "%s released", kind);
	else if (ident_pointee(id)) snprintf(out, cap, "%s pointee", kind);
	else if (ident_owned(id) && ident_destroy(id)) snprintf(out, cap, "%s free+destroy", kind);
	else if (ident_owned(id)) snprintf(out, cap, "%s free", kind);
	else if (ident_destroy(id)) snprintf(out, cap, "%s destroy", kind);
	else snprintf(out, cap, "%s", kind);
}

static const char *param_effect_name (uint8_t e)
{
	switch (e)
	{
	case IR_EFFECT_RELEASED: return "released";
	case IR_EFFECT_DROPPED: return "dropped";
	case IR_EFFECT_REINIT: return "reinit";
	case IR_EFFECT_NONE: return "none";
	case IR_EFFECT_MAYBE_RELEASED: return "maybe";
	default: return "escape";
	}
}

static const char *ret_effect_name (uint8_t e)
{
	switch (e)
	{
	case IR_RET_RELEASE: return "release";
	case IR_RET_DELETE: return "delete";
	case IR_RET_DROP: return "drop";
	default: return "none";
	}
}

static void dump_effects (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 1; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (!fn->has_effects || fn->is_extern) continue;
		printf("effects %.*s:", (int)fn->len, fn->name);
		for (uint32_t i = 0; i < fn->effect_count; i++)
			printf(" %u=%s", i, param_effect_name(fn->param_effects[i]));
		printf(" ret=%s\n", ret_effect_name(fn->ret_effect));
	}
}

static const char *escape_why_name (const Ident *id)
{
	if (id->escape_why == ESC_WHY_CAST) return "cast";
	if (id->escape_why == ESC_WHY_INDIRECT) return "indirect";
	if (id->escape_why == ESC_WHY_SLICE) return "dyn-index";
	if (id->escape_why == ESC_WHY_DYNIDX) return "dyn-array-index";
	if (id->escape_why == ESC_WHY_JOIN) return "join";
	if (id->escape_why == ESC_WHY_MAYBE) return "maybe";
	return NULL;
}

static void dump_idents (Destroyer *d)
{
	for (uint32_t i = 0; i < d->ident_count; i++) {
		Ident *id = d->idents + i;
		char act[32];
		const char *why = escape_why_name(id);

		ident_action(id, act, sizeof(act));
		if (id->global && id->root < d->ir->global_count) {
			IRGlobal *g = d->ir->globals + id->root;

			printf("ident %u: fn %u, %s '%.*s', birth +%u, death +%u", i, id->fn,
					act, (int)g->len, g->name, id->birth, id->last_use);
		} else
			printf("ident %u: fn %u, %s, birth +%u, death +%u", i, id->fn, act, id->birth, id->last_use);
		if (id->birth_line) printf(", line %u:%u", id->birth_line, id->birth_col);
		if (!id->global && id->name)
			printf(", name '%.*s'", (int)id->name_len, id->name);
		if (id->release_sym) printf(", release %s", id->release_sym);
		if (why) printf(", why %s", why);
		if (id->by) printf(", by '%.*s'", (int)id->by_len, id->by);
		printf("\n");
	}
}

static void dump_inserts (Destroyer *d)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;
		Ident *id = d->idents + in->ident;
		char act[32];

		if (in->defer == NO_DEFER && !in->dyn_kill && !ident_owned(id) && !ident_destroy(id) && !ident_pointee(id)) continue;
		ident_action(id, act, sizeof(act));
		if (in->defer != NO_DEFER)
			printf("insert %u: fn %u, %s id %u defer %u %s+%u\n", n++, in->fn, act, in->ident,
					in->defer, in->before ? "before " : "at ", in->point);
		else printf("insert %u: fn %u, %s id %u %s+%u\n", n++, in->fn, act, in->ident, in->before ? "before " : "at ", in->point);
	}
}

static void dump_owns_heap (Destroyer *d)
{
	for (uint32_t g = 0; g < d->ir->global_count; g++) {
		IRGlobal *gl = d->ir->globals + g;

		if (!gl->owns_heap) continue;
		printf("owns-heap: %.*s\n", (int)gl->len, gl->name);
	}
}

void dump_destroy (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *defer = ir->defers + i;

		printf("defer %u: fn %u, node %u, %s", i, defer->fn, defer->node, defer->smart ? "tracked" : "block");
		if (defer->smart) {
			printf(" '%.*s'", (int)defer->var_len, defer->var_name);
			if (defer->direct_release) printf(" release %s", defer->direct_release);
			if (defer->syn_fn != NO_REG) printf(" syn %s", ir->fns[defer->syn_fn].sym);
		}
		printf("\n");
	}
	dump_effects(d);
	dump_idents(d);
	dump_inserts(d);
	dump_owns_heap(d);
	if (ir->destroy_fn != NO_REG)
		printf("destroy fn: %s\n", ir->fns[ir->destroy_fn].sym);
}
