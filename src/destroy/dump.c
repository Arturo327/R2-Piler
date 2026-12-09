#include "destroy/destroy.h"

#include <stdio.h>

static void ident_action (const Ident *id, char *out, size_t cap)
{
	const char *kind = id->kind == IDENT_STACK ? "stack" : "heap";

	if (id->escaped) snprintf(out, cap, "%s escaped", kind);
	else if (id->released) snprintf(out, cap, "%s released", kind);
	else if (ident_free(id) && ident_destroy(id)) snprintf(out, cap, "%s free+destroy", kind);
	else if (ident_free(id)) snprintf(out, cap, "%s free", kind);
	else snprintf(out, cap, "%s destroy", kind);
}

static const char *param_effect_name (uint8_t e)
{
	switch (e)
	{
	case IR_EFFECT_FREED: return "freed";
	case IR_EFFECT_DROPPED: return "dropped";
	case IR_EFFECT_REINIT: return "reinit";
	case IR_EFFECT_NONE: return "none";
	default: return "escape";
	}
}

static const char *ret_effect_name (uint8_t e)
{
	switch (e)
	{
	case IR_RET_FREE: return "free";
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

static void dump_idents (Destroyer *d)
{
	for (uint32_t i = 0; i < d->ident_count; i++) {
		Ident *id = d->idents + i;
		char act[32];

		ident_action(id, act, sizeof(act));
		printf("ident %u: fn %u, %s, birth +%u, death +%u\n", i, id->fn, act, id->birth, id->last_use);
	}
}

static void dump_inserts (Destroyer *d)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;
		Ident *id = d->idents + in->ident;
		char act[32];

		if (!ident_free(id) && !ident_destroy(id)) continue;
		ident_action(id, act, sizeof(act));
		printf("insert %u: fn %u, %s id %u %s+%u\n", n++, in->fn, act, in->ident, in->before ? "before " : "at ", in->point);
	}
}

void dump_destroy (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *defer = ir->defers + i;

		printf("defer %u: fn %u, node %u, %s\n", i, defer->fn, defer->node, defer->smart ? "tracked" : "block");
	}
	dump_effects(d);
	dump_idents(d);
	dump_inserts(d);
	if (ir->destroy_fn != NO_REG)
		printf("destroy fn: %s\n", ir->fns[ir->destroy_fn].sym);
}