#include "destroy/destroy.h"
#include "ir/internal.h"

#include <string.h>

void init_destroyer (Destroyer *d, IR *ir, Sema *sema)
{
	memset(d, 0, sizeof(*d));
	d->ir = ir;
	d->root_arena = ir->arena;
	d->sema = sema;
}

static void warn_degraded (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *defer = ir->defers + i;

		if (!defer->smart || defer->warned) continue;
		defer->warned = 1;
		if (defer->var_name && defer->var_name[0] == '_') continue;
		error_report(d->sema->err, ERR_WARNING,
				(ErrorLoc){ defer->line, defer->col, defer->var_len },
				"'defer (%.*s)' degraded to a plain 'defer' by -X",
				(int)defer->var_len, defer->var_name);
	}
}

void clean_defer (Destroyer *d)
{
	d->defer_mode = DESTROY_BLOCK;
	warn_degraded(d);
	expand_defer_anchors(d->ir, 0);
	expand_edge_trampolines(d->ir);
	if (d->skip_summaries && !d->ir->type_fx_count) {
		d->slim_effects = 1;
		compute_effects(d);
		drop_empty_destroy(d);
		return;
	}
	summarize_effects(d);
	if (d->leak_report || d->dump_destroy) {
		d->defer_mode = DESTROY_DEFER_ONLY;
		d->diag_globals = 1;
		d->skip_record = !d->leak_report;
		analyze_all(d);
		d->skip_record = 0;
		d->diag_globals = 0;
		d->defer_mode = DESTROY_BLOCK;
	}
	drop_empty_destroy(d);
}

void run_destroyer (Destroyer *d)
{
	expand_defer_anchors(d->ir, 1);
	expand_edge_trampolines(d->ir);
	summarize_effects(d);
	analyze_all(d);
	insert_destroyers(d);
}
