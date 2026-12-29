#include "destroy/analysis.h"
static int insert_cmp (const void *a, const void *b)
{
	const Insertion *x = a;
	const Insertion *y = b;

	if (x->fn != y->fn) return x->fn < y->fn ? -1 : 1;
	if (x->point != y->point) return x->point < y->point ? -1 : 1;
	if (x->before != y->before) return x->before > y->before ? -1 : 1;
	if (x->capture != y->capture) return x->capture ? -1 : 1;
	if (x->arm_write != y->arm_write) return x->arm_write ? -1 : 1;
	int xe = x->cell && x->space == 2;
	int ye = y->cell && y->space == 2;

	if (xe != ye) return xe ? -1 : 1;
	if (xe && x->off != y->off) return x->off > y->off ? -1 : 1;
	if (x->birth != y->birth) return x->birth > y->birth ? -1 : 1;
	if ((x->defer != NO_DEFER) != (y->defer != NO_DEFER))
		return x->defer != NO_DEFER ? -1 : 1;
	if (x->defer != NO_DEFER && y->defer != NO_DEFER && x->defer != y->defer)
		return x->defer > y->defer ? -1 : 1;
	return 0;
}

void alloc_ident_table (Destroyer *d)
{
	if (d->idents) return;
	uint32_t total_regs = 0;

	for (uint32_t f = 0; f < d->ir->fn_count; f++)
		total_regs += d->ir->fns[f].reg_count;
	d->ident_cap = d->ir->instr_count + 2 * total_regs + 16;
	d->idents = arena_alloc(d->ir->arena, sizeof(Ident) * d->ident_cap);
	d->insert_cap = (d->ir->instr_count + total_regs) * 2 + 16;
	d->inserts = arena_alloc(d->ir->arena, sizeof(Insertion) * d->insert_cap);
	d->global_elem_cap = d->ir->instr_count + 16;
	d->global_elems = arena_alloc(d->ir->arena, sizeof(GlobalElem) * d->global_elem_cap);
	d->rel_site_cap = d->ir->instr_count + 16;
	d->rel_sites = arena_alloc(d->ir->arena, sizeof(RelSite) * d->rel_site_cap);
	d->pre_release_cap = d->ir->instr_count + 16;
	d->pre_releases = arena_alloc(d->ir->arena, sizeof(PreRelease) * d->pre_release_cap);
	d->cap_warned = arena_alloc(d->ir->arena, d->ir->fn_count ? d->ir->fn_count : 1);
	memset(d->cap_warned, 0, d->ir->fn_count ? d->ir->fn_count : 1);
	d->cap_warned_n = d->ir->fn_count;
	for (uint32_t f = 0; f < d->ir->fn_count; f++) {
		uint32_t n = fn_ret_count(d->ir, d->ir->fns + f);

		if (n > d->ret_stride_max) d->ret_stride_max = n;
	}
}

static void add_global_row (Destroyer *d, int32_t id, uint32_t fn, uint32_t point, uint8_t before)
{
	if (d->insert_count >= d->insert_cap) return;
	Insertion *ins = d->inserts + d->insert_count++;

	ins->fn = fn;
	ins->point = point;
	ins->ident = (uint32_t)id;
	ins->reg = d->idents[id].root;
	ins->birth = d->idents[id].birth;
	ins->off = 0;
	ins->before = before;
	ins->cell = 0;
	ins->global = 1;
	ins->space = 0;
	ins->edge = 0;
	ins->skip_destroy = 0;
	ins->defer = NO_DEFER;
	ins->dyn_kill = 0;
	ins->dyn_reg = NO_REG;
	ins->dyn_type = TYPE_VOID;
	ins->guard = 0;
	ins->fields_only = 0;
	ins->pre_only = 0;
	ins->capture = 0;
	ins->arm_write = 0;
	ins->pre_idx = 0;
	ins->arm_global = 0;
	ins->arm_idx = 0;
}

static void warn_public_globals (Destroyer *d)
{
	AST *ast = d->ir->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type != NODE_VAR_DEC && n->type != NODE_ARR_DEC) continue;
		if (!(n->flags & NODE_FLAG_PUB) || (n->flags & NODE_FLAG_IMPORTED)) continue;
		if (type_is_const(n->data_type) || (n->len && n->str[0] == '_')) continue;
		Symbol *s = n->sym != NO_SYMBOL ? d->ir->symtab->symbols + n->sym : NULL;
		int32_t gid = s && s->ir_id < d->global_count ? d->global_ids[s->ir_id] : -1;

		if (gid < 0 || !(d->idents[gid].owned || d->idents[gid].inited)) continue;
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ n->line, n->col, n->len },
				"public global '%.*s' is not const; it is not destroyed at module exit",
				(int)n->len, n->str);
	}
}

static int global_is_static (Destroyer *d, uint32_t g)
{
	SymbolTable *tab = d->ir->symtab;

	for (uint32_t i = 0; i < tab->count; i++) {
		Symbol *s = tab->symbols + i;

		if (s->kind == SYMBOL_VAR && s->ir_id == g) return s->is_static;
	}
	return 0;
}

static void schedule_module_rest (Destroyer *d, uint8_t *done, uint32_t point)
{
	SymbolTable *tab = d->ir->symtab;

	for (uint32_t i = tab->count; i > 0; i--) {
		Symbol *s = tab->symbols + i - 1;

		if (s->kind != SYMBOL_VAR || !s->is_static || s->ir_id >= d->global_count)
			continue;
		int32_t id = d->global_ids[s->ir_id];

		if (id >= 0 && d->idents[id].module_end) {
			add_global_row(d, id, d->ir->destroy_fn, point, 1);
			done[s->ir_id] = 1;
		}
	}
	for (uint32_t g = d->global_count; g > 0; g--) {
		int32_t id = d->global_ids[g - 1];

		if (id >= 0 && d->idents[id].module_end && !done[g - 1])
			add_global_row(d, id, d->ir->destroy_fn, point, 1);
	}
}

static void schedule_module (Destroyer *d)
{
	if (d->ir->destroy_fn == NO_REG) return;
	uint32_t count = d->ir->fns[d->ir->destroy_fn].count;
	uint32_t point = d->ir->destroy_globs_point;

	if (point >= count) point = count ? count - 1 : 0;
	uint8_t *done = alloc_bytes(d->ir, d->global_count ? d->global_count : 1);

	for (uint32_t i = d->ir->init_order_count; i > 0; i--) {
		uint32_t node = d->ir->init_order[i - 1];
		Symbol *s = d->ir->symtab->symbols + d->ir->ast->nodes[node].sym;

		if (s->depth || s->is_static || s->ir_id >= d->global_count) continue;
		int32_t id = d->global_ids[s->ir_id];

		if (id < 0 || !d->idents[id].module_end) continue;
		add_global_row(d, id, d->ir->destroy_fn, point, 1);
		done[s->ir_id] = 1;
	}
	schedule_module_rest(d, done, point);
}

static void finalize_private_global (IRGlobal *gl, Ident *p)
{
	if (!ident_owned(p) && !ident_destroy(p)) return;
	gl->owns_heap = p->owned;
	gl->release_sym = p->release_sym;
	p->module_end = 1;
}

static void finalize_globals (Destroyer *d)
{
	for (uint32_t g = 0; g < d->global_count; g++) {
		int32_t id = d->global_ids[g];
		IRGlobal *gl = d->ir->globals + g;

		if (id < 0) continue;
		Ident *p = d->idents + id;

		if (gl->is_extern || p->escaped || p->released || p->dropped) continue;
		if (global_is_static(d, g)) {
			if (!ident_owned(p) && !ident_destroy(p)) continue;
			gl->owns_heap = p->owned;
			gl->release_sym = p->release_sym;
			p->module_end = 1;
			continue;
		}
		if (!gl->is_pub) {
			finalize_private_global(gl, p);
			continue;
		}
		if (!gl->is_const) continue;
		if (!ident_owned(p) && !ident_destroy(p)) continue;
		gl->owns_heap = p->owned;
		gl->release_sym = p->release_sym;
		p->module_end = 1;
	}
	schedule_module(d);
}

void drop_empty_destroy (Destroyer *d)
{
	IR *ir = d->ir;

	if (ir->destroy_fn == NO_REG || ir->destroy_dep_count
			|| ir->fns[ir->destroy_fn].count > DESTROY_GUARD_INSTRS) return;
	for (uint32_t i = 0; i < d->insert_count; i++)
		if (d->inserts[i].fn == ir->destroy_fn) return;
	if (ir->destroy_all_fn != NO_REG && ir->destroy_all_fn == ir->fn_count - 1
			&& ir->destroy_fn == ir->fn_count - 2) {
		ir->instr_count = ir->fns[ir->destroy_fn].start;
		ir->fn_count -= 2;
		if (ir->global_count && ir->destroy_done_global == ir->global_count - 1)
			ir->global_count--;
	} else if (ir->destroy_fn == ir->fn_count - 1) {
		ir->instr_count = ir->fns[ir->destroy_fn].start;
		ir->fn_count--;
	}
	ir->destroy_fn = NO_REG;
	ir->destroy_all_fn = NO_REG;
	ir->destroy_done_global = NO_REG;
	ir->destroy_globs_point = 0;
}

static void leak_build_chain_rows (Destroyer *d)
{
	d->ident_chain_row = alloc_bytes(d->ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_chain_row, 0, d->ident_count);
	for (uint32_t i = 0; i < d->ident_count; i++) {
		Ident *p = d->idents + i;
		int32_t x;

		if (!d->ident_has_row[i]) continue;
		if (!ident_owned(p) && !ident_destroy(p) && !ident_pointee(p)
				&& !d->ident_special_row[i])
			continue;
		x = (int32_t)i;
		while (x >= 0) {
			int32_t up = d->idents[x].alias_of;

			d->ident_chain_row[x] = 1;
			if (up == x) break;
			x = up;
		}
	}
	for (uint32_t m = 0; m < d->ident_count; m++) {
		int32_t x = (int32_t)m;

		while (x >= 0) {
			Ident *p = d->idents + x;
			int32_t up = p->alias_of;

			if (d->ident_has_row[x] && (ident_owned(p) || ident_destroy(p)
					|| ident_pointee(p) || d->ident_special_row[x])) {
				d->ident_chain_row[m] = 1;
				break;
			}
			if (up == x) break;
			x = up;
		}
	}
}

static void leak_build_rows (Destroyer *d)
{
	IR *ir = d->ir;

	d->ident_has_row = alloc_bytes(ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_has_row, 0, d->ident_count);
	d->ident_special_row = alloc_bytes(ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_special_row, 0, d->ident_count);
	d->ident_has_alias = alloc_bytes(ir, d->ident_count ? d->ident_count : 1);
	memset(d->ident_has_alias, 0, d->ident_count);
	d->defer_has_row = alloc_bytes(ir, ir->defer_count ? ir->defer_count : 1);
	memset(d->defer_has_row, 0, ir->defer_count);
	for (uint32_t i = 0; i < d->ident_count; i++)
		if (d->idents[i].alias_of >= 0 && !d->idents[i].dropped)
			d->ident_has_alias[d->idents[i].alias_of] = 1;
	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *in = d->inserts + i;

		if (in->ident < d->ident_count) {
			d->ident_has_row[in->ident] = 1;
			if (in->defer != NO_DEFER || in->global || in->edge)
				d->ident_special_row[in->ident] = 1;
		}
		if (in->defer != NO_DEFER && in->defer < ir->defer_count)
			d->defer_has_row[in->defer] = 1;
	}
	leak_build_chain_rows(d);
}

static int leak_defer_row (Destroyer *d, uint32_t idx)
{
	return idx < d->ir->defer_count && d->defer_has_row && d->defer_has_row[idx];
}

static int leak_ident_row (Destroyer *d, int32_t id)
{
	return id >= 0 && (uint32_t)id < d->ident_count && d->ident_has_row
		&& d->ident_has_row[id];
}

static uint16_t leak_ident_line (Destroyer *d, Ident *p)
{
	IRFn *fn = d->ir->fns + p->fn;

	if (p->birth < fn->count) {
		uint16_t line = d->ir->instrs[fn->start + p->birth].line;

		if (line) return line;
	}
	if (p->birth_line) return p->birth_line;
	if (fn->decl != NO_NODE && fn->decl < d->ir->ast->count)
		return d->ir->ast->nodes[fn->decl].line;
	return 1;
}

static uint16_t leak_ident_col (Destroyer *d, Ident *p)
{
	IRFn *fn = d->ir->fns + p->fn;

	if (p->birth < fn->count) {
		uint16_t col = d->ir->instrs[fn->start + p->birth].col;

		if (col) return col;
	}
	if (p->birth_col) return p->birth_col;
	if (fn->decl != NO_NODE && fn->decl < d->ir->ast->count) {
		uint16_t col = d->ir->ast->nodes[fn->decl].col;

		if (col) return col;
	}
	return 1;
}

static int leak_snap_missed (Destroyer *d, int32_t id)
{
	for (uint32_t i = 0; i < d->ir->defer_count; i++) {
		IRDefer *df = d->ir->defers + i;

		if (df->snap_id == (uint32_t)id && df->smart && df->snap_seen
				&& !df->returns_value && !leak_defer_row(d, i))
			return 1;
	}
	return 0;
}

static int leak_ident_emitted (Destroyer *d, int32_t id)
{
	return id >= 0 && (uint32_t)id < d->ident_count && d->ident_chain_row
			&& d->ident_chain_row[id];
}

static int leak_ident_has_alias (Destroyer *d, int32_t id)
{
	return id >= 0 && (uint32_t)id < d->ident_count && d->ident_has_alias[id];
}

static int defer_borrowed_param (Destroyer *d, IRDefer *df)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + df->fn;
	uint32_t slot = NO_REG;

	for (uint32_t k = 0; k < fn->count; k++) {
		IRInstr *in = ir->instrs + fn->start + k;

		if (in->op == IR_PARAM && in->dst == df->var_reg) {
			slot = in->target;
			break;
		}
		if (in->op != IR_PARAM && k > fn->param_count + 2) break;
	}
	if (slot == NO_REG || !fn->has_effects || !fn->param_effects) return 0;
	if (slot >= fn->effect_count) return 0;
	return fn->param_effects[slot] == IR_EFFECT_NONE;
}

static void defer_borrowed_warns (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!df->smart || df->cell_target || !df->snap_seen) continue;
		if (!defer_borrowed_param(d, df)) continue;
		if (df->var_name && df->var_name[0] == '_') continue;
		error_report(d->sema->err, ERR_WARNING,
				(ErrorLoc){ df->line, df->col, df->var_len },
				"'defer (%.*s)' on borrowed parameter '%.*s' runs when the"
				" local handle dies; the value itself is not released"
				" automatically by the compiler",
				(int)df->var_len, df->var_name, (int)df->var_len, df->var_name);
	}
}

static int leak_slice_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line, uint16_t col)
{
	const char *what;
	const char *tail;

	if (p->escape_why != ESC_WHY_SLICE && p->escape_why != ESC_WHY_DYNIDX)
		return 0;
	if (!(p->owned || p->inited)) return 0;
	if (p->warned || (p->name && p->name[0] == '_')) return 0;
	p->warned = 1;
	what = p->escape_why == ESC_WHY_DYNIDX ? "class array" : "class slice";
	tail = p->escape_why == ESC_WHY_DYNIDX
		? "deleting the array" : "deleting the slice";
	if (p->name)
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, p->name_len },
				"'%.*s' in '%.*s' holds class elements built through a"
				" dynamic index; their destructors are not inserted"
				" automatically; destroy the elements explicitly before"
				" %s",
				(int)p->name_len, p->name, (int)fn->len, fn->name, tail);
	else
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"%s in '%.*s' holds elements built through a"
				" dynamic index; their destructors are not inserted"
				" automatically; destroy the elements explicitly before"
				" %s",
				what, (int)fn->len, fn->name, tail);
	return 1;
}

static void leak_defer_warns (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!d->leak_report || !df->smart || !df->snap_seen || df->returns_value || leak_defer_row(d, i))
			continue;
		IRFn *fn = ir->fns + df->fn;
		error_report(d->sema->err, ERR_WARNING,
				(ErrorLoc){ df->line, df->col, df->var_len },
				"leak-report: 'defer (%.*s)' in '%.*s' never releases its value",
				(int)df->var_len, df->var_name, (int)fn->len, fn->name);
	}
}

static void leak_cast_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line, uint16_t col)
{
	if (p->name)
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, p->name_len },
				"'%.*s' escapes in '%.*s' through a cast that loses its"
				" type ('any'/'ptr void') and will not be released"
				" automatically; free it before the cast or keep the"
				" typed pointer in an 'own(...)' variable",
				(int)p->name_len, p->name, (int)fn->len, fn->name);
	else
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"owned value allocated here escapes in '%.*s' through a"
				" cast that loses its type ('any'/'ptr void') and will"
				" not be released automatically; free it before the cast"
				" or keep the typed pointer in an 'own(...)' variable",
				(int)fn->len, fn->name);
}

static void leak_indirect_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line, uint16_t col)
{
	if (p->name)
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, p->name_len },
				"'%.*s' escapes in '%.*s' through an indirect call whose"
				" target could not be proven to release it and will not"
				" be released automatically; free it before the call or"
				" annotate the call's targets 'own(...)'",
				(int)p->name_len, p->name, (int)fn->len, fn->name);
	else
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"owned value allocated here escapes in '%.*s' through an"
				" indirect call whose target could not be proven to"
				" release it and will not be released automatically; free"
				" it before the call or annotate the call's targets"
				" 'own(...)'",
				(int)fn->len, fn->name);
}

static int leak_warn_seen (Destroyer *d, Ident *p, IRFn *fn, uint16_t line, uint8_t why)
{
	uint64_t key = ((uint64_t)line << 32) | ((uint64_t)(fn - d->ir->fns) << 8)
			| why;
	uint64_t name_key = p->name ? (uint64_t)(uintptr_t)p->name : 0;

	key ^= name_key * 0x9E3779B97F4A7C15ull;
	for (uint32_t i = 0; i < d->warn_key_count; i++)
		if (d->warn_keys[i] == key) return 1;
	if (d->warn_key_count >= d->warn_key_cap) {
		uint32_t cap = d->warn_key_cap ? d->warn_key_cap * 2 : 32;

		d->warn_keys = arena_realloc(d->ir->arena, d->warn_keys,
				sizeof(uint64_t) * d->warn_key_cap, sizeof(uint64_t) * cap);
		d->warn_key_cap = cap;
	}
	d->warn_keys[d->warn_key_count++] = key;
	return 0;
}

static void leak_escape_warn (Destroyer *d, Ident *p, IRFn *fn, uint16_t line, uint16_t col)
{
	if (leak_warn_seen(d, p, fn, line, p->escape_why)) return;
	if (p->escape_why == ESC_WHY_CAST) {
		leak_cast_warn(d, p, fn, line, col);
		return;
	}
	if (p->escape_why == ESC_WHY_INDIRECT) {
		leak_indirect_warn(d, p, fn, line, col);
		return;
	}
	if (p->name) error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, p->name_len },
			"'%.*s' escapes in '%.*s' and will not be released"
			" automatically; free it before it escapes or annotate"
			" the destination 'borrow'/'consume'/'own(...)'",
			(int)p->name_len, p->name, (int)fn->len, fn->name);
	else error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
			"owned value allocated here escapes in '%.*s' and will not be"
			" released automatically; free it before it escapes or"
			" annotate the destination 'borrow'/'consume'/'own(...)'",
			(int)fn->len, fn->name);
}

static int ident_has_rel_site (Destroyer *d, int32_t id)
{
	for (uint32_t i = 0; i < d->rel_site_count; i++)
		if (d->rel_sites[i].id == id) return 1;
	return 0;
}

static int rel_site_block (Destroyer *d, int32_t id, uint32_t block)
{
	for (uint32_t i = 0; i < d->rel_site_count; i++)
		if (d->rel_sites[i].id == id && d->rel_sites[i].block == block)
			return 1;
	return 0;
}

static int rel_block_is_exit (IR *ir, CfgBlock *blk)
{
	if (!blk->count) return 1;
	IRInstr *last = ir->instrs + blk->start + blk->count - 1;

	return last->op == IR_RET || last->op == IR_RETHI || !blk->succ_count;
}

static void cond_build_cfg (Destroyer *d, IRFn *fn, Cfg *cfg)
{
	IR *ir = d->ir;

	cfg_label_span(ir, fn, &cfg->lbase, &cfg->lcount);
	uint32_t labels = cfg->lcount ? cfg->lcount : 1;
	cfg->blocks = arena_alloc(ir->arena, sizeof(CfgBlock) * (fn->count ? fn->count : 1));
	cfg->lmap = arena_alloc(ir->arena, sizeof(uint32_t) * labels);
	cfg->lrefs = arena_alloc(ir->arena, sizeof(uint32_t) * labels);
	cfg->work = arena_alloc(ir->arena, sizeof(uint32_t) * (fn->count ? fn->count : 1));
	memset(cfg->lmap, 0xFF, sizeof(uint32_t) * labels);
	cfg_fill_blocks(ir->arena, ir, fn, cfg->blocks, &cfg->block_count);
	cfg_build_lmap(ir, cfg);
	cfg_build_edges(ir, cfg);
	cfg_mark_reachable(cfg);
}

typedef struct CondBfs {
	Destroyer *d;
	int32_t id;
	Cfg *cfg;
	uint8_t *seen;
	uint32_t *queue;
	uint32_t qt;
} CondBfs;

static void cond_bfs_succs (CondBfs *cx, CfgBlock *blk)
{
	for (uint32_t s = 0; s < blk->succ_count; s++) {
		uint32_t nb = blk->succ[s];

		if (cx->seen[nb] || rel_site_block(cx->d, cx->id, nb)
				|| !cx->cfg->blocks[nb].reachable)
			continue;
		cx->seen[nb] = 1;
		cx->queue[cx->qt++] = nb;
	}
}

static int cond_release_path (Destroyer *d, Ident *p, int32_t id)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + p->fn;

	if (!ident_has_rel_site(d, id)) return 0;
	Cfg cfg;
	cond_build_cfg(d, fn, &cfg);
	uint8_t *seen = alloc_bytes(ir, cfg.block_count ? cfg.block_count : 1);
	uint32_t *queue = arena_alloc(ir->arena, sizeof(uint32_t) * (cfg.block_count ? cfg.block_count : 1));
	uint32_t entry = CFG_NO_BLOCK;

	for (uint32_t b = 0; b < cfg.block_count; b++)
		if (cfg.blocks[b].start == fn->start) entry = b;
	if (entry == CFG_NO_BLOCK || rel_site_block(d, id, entry)) return 0;
	uint32_t qh = 0;
	uint32_t qt = 0;

	seen[entry] = 1;
	queue[qt++] = entry;
	CondBfs cx = { .d = d, .id = id, .cfg = &cfg, .seen = seen, .queue = queue, .qt = qt };
	int found = 0;

	while (qh < cx.qt && !found) {
		uint32_t b = queue[qh++];
		CfgBlock *blk = cfg.blocks + b;

		if (rel_block_is_exit(ir, blk)) {
			found = 1;
			break;
		}
		cx.qt = qt;
		cond_bfs_succs(&cx, blk);
		qt = cx.qt;
	}
	return found;
}

typedef struct LeakWarnSpec {
	Destroyer *d;
	uint32_t id;
	Ident *p;
	IRFn *fn;
	uint16_t line;
	uint16_t col;
} LeakWarnSpec;

static void leak_ident_warn (LeakWarnSpec *sp)
{
	Destroyer *d = sp->d;
	uint32_t id = sp->id;
	Ident *p = sp->p;
	IRFn *fn = sp->fn;
	uint16_t line = sp->line;
	uint16_t col = sp->col;

	if (d->defer_mode == DESTROY_TRACKED && p->escaped && !p->returned
			&& p->escape_why != ESC_WHY_JOIN
			&& p->escape_why != ESC_WHY_MAYBE
			&& !p->defer_only && (p->owned || p->inited)
			&& !leak_ident_has_alias(d, (int32_t)id)
				&& !leak_ident_emitted(d, (int32_t)id)
				&& !(p->name && p->name[0] == '_'))
		leak_escape_warn(d, p, fn, line, col);
	else if (d->leak_report && d->defer_mode == DESTROY_TRACKED
			&& (p->may_released || cond_release_path(d, p, (int32_t)id))
			&& !p->returned && !p->defer_only
			&& (p->owned || p->inited)
			&& !(leak_ident_row(d, (int32_t)id) && ident_owned(p))
			&& !(p->name && p->name[0] == '_')
			&& !leak_warn_seen(d, p, fn, line, 200))
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"owned value allocated here is released only on some paths in"
				" '%.*s' and may leak on the others; release it on every path"
				" or on none",
				(int)fn->len, fn->name);
	else if (d->leak_report && p->unproven
			&& !leak_warn_seen(d, p, fn, line, 201))
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"leak-report: value in '%.*s' could not be proven released"
				" (analysis gave up); it may leak",
				(int)fn->len, fn->name);
	else if (d->leak_report && ident_owned(p) && !leak_ident_row(d, (int32_t)id)
			&& !leak_snap_missed(d, (int32_t)id))
		error_report(d->sema->err, ERR_WARNING, (ErrorLoc){ line, col, 1 },
				"leak-report: owned value in '%.*s' is never released",
				(int)fn->len, fn->name);
}

static void leak_global_warn (Destroyer *d, IR *ir, Ident *p, int32_t id)
{
	if (!d->leak_report || !p->owned || p->released || p->dropped) return;
	if (leak_ident_row(d, id) || p->root >= ir->global_count) return;
	IRGlobal *g = ir->globals + p->root;

	if (g->is_pub && !g->is_const) return;
	uint16_t line = leak_ident_line(d, p);
	uint16_t col = leak_ident_col(d, p);
	const char *nm = g->name;
	uint32_t nlen = g->len;
	if (nlen > 3 && nm[0] == 's' && nm[1] == 'v' && nm[2] == '_') {
		uint32_t u = 3;

		while (u < nlen && nm[u] >= '0' && nm[u] <= '9') u++;
		if (u < nlen && nm[u] == '_') {
			nm += u + 1;
			nlen -= u + 1;
		}
	}
	error_report(d->sema->err, ERR_WARNING,
			(ErrorLoc){ line, col, (uint16_t)nlen },
			"leak-report: global '%.*s' holds an owned"
			" value that is never released",
			(int)nlen, nm);
}

static void leak_report_pass (Destroyer *d)
{
	IR *ir = d->ir;

	if (d->defer_mode == DESTROY_BLOCK) return;
	leak_build_rows(d);
	leak_defer_warns(d);
	defer_borrowed_warns(d);
	for (uint32_t id = 0; id < d->ident_count; id++) {
		Ident *p = d->idents + id;


		if (p->global) {
			leak_global_warn(d, ir, p, (int32_t)id);
			continue;
		}
		if ((p->released || p->dropped) && !p->may_released
				&& !ident_has_rel_site(d, (int32_t)id)
				&& p->escape_why != ESC_WHY_SLICE) continue;
		IRFn *fn = ir->fns + p->fn;
		uint16_t line = leak_ident_line(d, p);
		uint16_t col = leak_ident_col(d, p);

		if (leak_slice_warn(d, p, fn, line, col)) continue;
		LeakWarnSpec sp = { .d = d, .id = id, .p = p, .fn = fn,
				.line = line, .col = col };

		leak_ident_warn(&sp);
	}
}

static void collect_special_records (Destroyer *d)
{
	uint32_t idents = d->ident_count;
	uint32_t inserts = d->insert_count;

	for (uint32_t f = 0; f < d->ir->fn_count; f++) {
		IRFn *fn = d->ir->fns + f;
		uint32_t decl = fn->decl;

		if (fn->is_extern || fn->count < 2 || decl == NO_NODE
				|| decl >= d->ir->ast->count)
			continue;
		if (!(d->ir->ast->nodes[decl].flags
				& (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
			continue;
		analyze_body(d, f, 2);
	}
	d->ident_count = idents;
	d->insert_count = inserts;
}

void analyze_all (Destroyer *d)
{
	alloc_ident_table(d);
	d->ident_count = 0;
	d->insert_count = 0;
	d->pre_release_count = 0;
	d->global_count = d->ir->global_count;
	d->global_ids = alloc_minus1(d->ir, d->global_count);
	d->global_value = alloc_minus1(d->ir, d->global_count);
	collect_special_records(d);
	for (uint32_t f = 0; f < d->ir->fn_count; f++)
		if (fn_eligible(d, f)) analyze_body(d, f, 0);
	if (d->defer_mode != DESTROY_DEFER_ONLY) {
		finalize_globals(d);
		warn_public_globals(d);
	}
	leak_report_pass(d);
	if (d->insert_count)
		qsort(d->inserts, d->insert_count, sizeof(Insertion), insert_cmp);
	drop_empty_destroy(d);
}
