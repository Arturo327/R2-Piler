#include "destroy/destroy.h"
#include "ir/internal.h"

#include <string.h>

void init_destroyer (Destroyer *d, IR *ir, Sema *sema)
{
	memset(d, 0, sizeof(*d));
	d->ir = ir;
	d->sema = sema;
	d->free_fn = NO_REG;
	compute_effects(d);
}

void clean_defer (Destroyer *d)
{
	expand_defer_anchors(d->ir);
	summarize_effects(d);
	drop_empty_destroy(d);
}

void run_destroyer (Destroyer *d)
{
	expand_defer_anchors(d->ir);
	summarize_effects(d);
	analyze_all(d);
	insert_destroyers(d);
}