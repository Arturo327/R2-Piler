#include "destroy/destroy.h"
#include "ir/internal.h"

void init_destroyer (Destroyer *d, IR *ir, Sema *sema)
{
	d->ir = ir;
	d->sema = sema;
}

void clean_defer (Destroyer *d)
{
	expand_defer_anchors(d->ir);
}

void run_destroyer (Destroyer *d)
{
	expand_defer_anchors(d->ir);
}