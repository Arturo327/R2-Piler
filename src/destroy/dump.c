#include "destroy/destroy.h"

#include <stdio.h>

void dump_destroy (IR *ir, Sema *sema)
{
	(void)sema;
	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *d = ir->defers + i;

		printf("defer %u: fn %u, body %u..%u, node %u, %s\n", i, d->fn,
				d->body_start, d->body_start + d->body_count, d->node,
				d->smart ? "tracked" : "block");
	}
	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		for (uint32_t k = 0; k < fn->count; k++) {
			uint32_t at = fn->start + k;

			if (ir->origins[at] != IR_ORIGIN_DEFER_ANCHOR) continue;
			printf("fn %.*s: defer %u at +%u\n", (int)fn->len, fn->name,
					ir->origin_ids[at], k);
		}
	}
	if (ir->destroy_fn != NO_REG)
		printf("destroy fn: %s\n", ir->fns[ir->destroy_fn].sym);
}