#include "r2i/internal.h"
#include "ir/internal.h"
#include "sema/common.h"

#include <string.h>

#include "parser/operators.h"

static int r2i_ptr_like (TypeId t)
{
	switch (type_kind(type_repr(t)))
	{
	case TK_PTR: case TK_SLICE: case TK_ARRAY: return 1;
	default: return 0;
	}
}

static const char *param_marker (ASTNode *n, uint8_t eff)
{
	int ptr = r2i_ptr_like(n->data_type) || (n->flags & NODE_FLAG_REF_LOWERED);

	if (!ptr) return NULL;
	if (eff == IR_EFFECT_NONE) return "borrow";
	if (eff == IR_EFFECT_RELEASED) return "consume";
	return NULL;
}

static void r2i_print_cell_mark (R2i *r, uint8_t kind, const char *rel)
{
	if (kind == 1) {
		r2i_printf(r, "consume ");
		return;
	}
	if (kind == 3) {
		r2i_printf(r, "borrow ");
		return;
	}
	if (kind != 2) return;
	const char *def = r->ir->dealloc_fn != NO_REG ? r->ir->fns[r->ir->dealloc_fn].sym : "free";
	if (!rel || strcmp(rel, def) == 0) r2i_printf(r, "own ");
	else r2i_printf(r, "own(%s) ", rel);
}

static void r2i_print_marked_type (R2i *r, TypeId t, uint8_t kind, const char *rel)
{
	if (type_is_const(t)) {
		r2i_printf(r, "const ");
		r2i_print_marked_type(r, type_unconst_of(t), kind, rel);
		return;
	}
	if (t >= TYPE_COUNT && type_kind(t) == TK_PTR) {
		r2i_printf(r, "ptr ");
		r2i_print_cell_mark(r, kind, rel);
		r2i_print_type(r, types[t].base);
		return;
	}
	r2i_print_type(r, t);
}

static void r2i_make_param (R2i *r, ASTNode *n, int variadic, const char *mark, uint8_t cell, const char *cell_rel, const char *own_rel)
{
	if (n->str) r2i_printf(r, "%.*s", (int)n->len, n->str);
	if (n->flags & NODE_FLAG_SELF) return;
	if (n->str) r2i_printf(r, " : ");
	if (n->flags & NODE_FLAG_REF_LOWERED) {
		r2i_printf(r, "&");
		if (cell) r2i_print_cell_mark(r, cell, cell_rel);
		else if (mark) r2i_printf(r, "%s ", mark);
		r2i_print_type(r, types[n->data_type].base);
	} else if (variadic) {
		r2i_printf(r, "...");
		if (mark) r2i_printf(r, "%s ", mark);
		r2i_print_type(r, types[n->data_type].base);
	} else {
		if (own_rel) r2i_print_cell_mark(r, 2, own_rel);
		else if (mark) r2i_printf(r, "%s ", mark);
		if (cell) r2i_print_marked_type(r, n->data_type, cell, cell_rel);
		else r2i_print_type(r, n->data_type);
	}
	if (n->child != NO_NODE) {
		r2i_printf(r, " = ");
		r2i_print_expr(r, n->child);
	}
}

static void r2i_make_params (R2i *r, ASTNode *args, IRFn *fn)
{
	int typed = (args->flags & NODE_FLAG_VARARG_TYPED) != 0;
	uint32_t slot = (uint32_t)fn_uses_sret(r->ir, args->next_bro);
	uint32_t p = args->child;
	int first = 1;

	while (p != NO_NODE) {
		ASTNode *n = r->ir->ast->nodes + p;
		int variadic = typed && n->next_bro == NO_NODE;
		uint8_t eff = fn && fn->has_effects && slot < fn->effect_count
				? fn->param_effects[slot] : IR_EFFECT_ESCAPE;
		uint8_t cell = fn && fn->param_cell && slot < fn->param_count
				? fn->param_cell[slot] : 0;
		const char *cell_rel = cell && fn->param_cell_release
				? fn->param_cell_release[slot] : NULL;
		const char *own_rel = fn && fn->param_releases && slot < fn->param_count
				? fn->param_releases[slot] : NULL;
		uint32_t eight = struct_eightbytes(n->data_type);

		if (!first) r2i_printf(r, ", ");
		first = 0;
		r2i_make_param(r, n, variadic, param_marker(n, eff), variadic ? 0 : cell, cell_rel,
				variadic ? NULL : own_rel);
		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(n->data_type);
		p = n->next_bro;
	}
	if (args->flags & NODE_FLAG_VARARG) {
		uint8_t eff = fn && fn->has_vararg_effect ? fn->vararg_effect : IR_EFFECT_ESCAPE;
		const char *mark = eff == IR_EFFECT_NONE ? "borrow"
				: (eff == IR_EFFECT_RELEASED ? "consume" : NULL);

		if (!first) r2i_printf(r, ", ");
		r2i_printf(r, "...");
		if (mark) r2i_printf(r, " %s", mark);
	}
}

static void r2i_print_ret_marker (R2i *r, uint8_t eff, const char *rel)
{
	if (eff == IR_RET_DROP) {
		r2i_printf(r, "own(drop) ");
		return;
	}
	if (eff != IR_RET_RELEASE && eff != IR_RET_DELETE) return;
	const char *def = r->ir->dealloc_fn != NO_REG ? r->ir->fns[r->ir->dealloc_fn].sym : "free";
	if (!rel || strcmp(rel, def) == 0)
		r2i_printf(r, eff == IR_RET_DELETE ? "own(delete) " : "own ");
	else r2i_printf(r, "own(%s) ", rel);
}

static void r2i_make_ret (R2i *r, ASTNode *ret, IRFn *fn)
{
	uint32_t n = ast_ret_count(r->ir->ast, (uint32_t)(ret - r->ir->ast->nodes));

	for (uint32_t i = 0; i < n; i++) {
		ASTNode *rn = r->ir->ast->nodes + ast_ret_at(r->ir->ast,
				(uint32_t)(ret - r->ir->ast->nodes), i);
		uint8_t eff = IR_RET_NONE;
		const char *rel = NULL;

		if (fn && fn->has_effects) {
			eff = fn->ret_count > 1
					? (fn->ret_effects ? fn->ret_effects[i] : IR_RET_NONE)
					: fn->ret_effect;
			rel = fn->ret_count > 1
					? (fn->ret_releases ? fn->ret_releases[i] : NULL)
					: fn->ret_release;
		}
		r2i_printf(r, i ? ", " : " : ");
		uint32_t nslot = fn && fn->ret_count > 1 ? fn->ret_count : 1;
		int cell = fn && fn->ret_cell && i < nslot && fn->ret_cell[i];

		if (cell) r2i_print_marked_type(r, rn->data_type, 2, fn->ret_cell_release[i]);
		else {
			r2i_print_ret_marker(r, eff, rel);
			r2i_print_type(r, rn->data_type);
		}
	}
}

static const char *fx_effect_name (uint8_t eff)
{
	switch (eff)
	{
	case IR_EFFECT_NONE: return "none";
	case IR_EFFECT_RELEASED: return "released";
	case IR_EFFECT_DROPPED: return "dropped";
	case IR_EFFECT_REINIT: return "reinit";
	case IR_EFFECT_MAYBE_RELEASED: return "maybe";
	default: return "escape";
	}
}

static uint8_t sim_plain_effect (IRFn *fn, ASTNode *n, uint32_t wslot, uint8_t eff)
{
	int ptr = r2i_ptr_like(n->data_type);
	const char *own_rel = fn && fn->param_releases && wslot < fn->param_count
			? fn->param_releases[wslot] : NULL;

	if (own_rel) return IR_EFFECT_RELEASED;
	if (ptr && eff == IR_EFFECT_NONE) return IR_EFFECT_NONE;
	if (ptr && eff == IR_EFFECT_RELEASED) return IR_EFFECT_RELEASED;
	return ptr ? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
}

static uint8_t sim_ref_effect (IRFn *fn, ASTNode *n, uint32_t wslot, uint8_t eff)
{
	uint8_t cell = fn && fn->param_cell && wslot < fn->param_count
			? fn->param_cell[wslot] : 0;
	int ptr = r2i_ptr_like(n->data_type);
	int marked = r2i_ptr_like(n->data_type)
			|| (n->flags & NODE_FLAG_REF_LOWERED);

	if (cell) {
		if (cell == 3) return IR_EFFECT_NONE;
		return ptr ? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
	}
	if (marked && eff == IR_EFFECT_NONE) return IR_EFFECT_NONE;
	if (marked && eff == IR_EFFECT_RELEASED)
		return ptr ? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
	return ptr ? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
}

static uint8_t sim_param_effect (IRFn *fn, ASTNode *n, uint32_t wslot, int variadic)
{
	uint8_t eff = fn && fn->has_effects && wslot < fn->effect_count
			? fn->param_effects[wslot] : IR_EFFECT_ESCAPE;
	int ptr = r2i_ptr_like(n->data_type);

	if (variadic) {
		if (ptr && eff == IR_EFFECT_NONE) return IR_EFFECT_NONE;
		if (ptr && eff == IR_EFFECT_RELEASED) return IR_EFFECT_RELEASED;
		return IR_EFFECT_ESCAPE;
	}
	if (n->flags & NODE_FLAG_REF_LOWERED)
		return sim_ref_effect(fn, n, wslot, eff);
	return sim_plain_effect(fn, n, wslot, eff);
}

static void sim_self_effect (R2i *r, IRFn *fn, ASTNode *decl, uint8_t *sim)
{
	if (decl->type != NODE_FN_DEC || !(decl->flags & NODE_FLAG_METHOD))
		return;
	AST *ast = r->ir->ast;
	ASTNode *args = ast->nodes + decl->child;
	uint32_t first = args->child;
	int has_self = first != NO_NODE && (ast->nodes[first].flags & NODE_FLAG_SELF);

	if (!has_self && !(decl->flags & NODE_FLAG_DESTROY)) return;
	if (!has_self) {
		if (fn->param_count) sim[0] = IR_EFFECT_DROPPED;
		return;
	}
	uint32_t slot = (uint32_t)fn_uses_sret(r->ir, args->next_bro);

	if (slot >= fn->param_count || decl->sym == NO_SYMBOL) return;
	if (decl->flags & NODE_FLAG_INIT) {
		uint32_t owner = r->sema->table.symbols[decl->sym].owner;

		sim[slot] = class_destroy_node(r->sema, owner) == NO_NODE
				? IR_EFFECT_NONE : IR_EFFECT_REINIT;
	} else if (decl->flags & NODE_FLAG_DESTROY) sim[slot] = IR_EFFECT_DROPPED;
	else sim[slot] = IR_EFFECT_NONE;
}

static void sim_params (R2i *r, IRFn *fn, ASTNode *decl, uint8_t *sim,
		uint8_t *pva, uint8_t *pve)
{
	AST *ast = r->ir->ast;
	ASTNode *args = ast->nodes + decl->child;
	uint32_t sr = (uint32_t)fn_uses_sret(r->ir, args->next_bro);
	uint32_t slot = sr;
	uint32_t wslot = sr;
	uint32_t last = sr;
	int typed = (args->flags & NODE_FLAG_VARARG_TYPED) != 0;

	memset(sim, IR_EFFECT_NONE, fn->param_count);
	sim_self_effect(r, fn, decl, sim);
	for (uint32_t p = args->child; p != NO_NODE; p = ast->nodes[p].next_bro) {
		ASTNode *pn = ast->nodes + p;
		int variadic = typed && pn->next_bro == NO_NODE;
		uint32_t eight;

		last = slot;
		if (!(pn->flags & NODE_FLAG_SELF)) {
			uint8_t eff = sim_param_effect(fn, pn, wslot, variadic);

			if (slot < fn->param_count) sim[slot] = eff;
		}
		eight = struct_eightbytes(pn->data_type);
		slot += eight ? eight : 1u + (uint32_t)type_dyn_rank(pn->data_type);
		wslot = slot;
	}
	*pva = 0;
	*pve = IR_EFFECT_NONE;
	if (args->flags & NODE_FLAG_VARARG) {
		uint8_t eff = fn->has_vararg_effect ? fn->vararg_effect
				: IR_EFFECT_ESCAPE;

		*pva = 1;
		if (eff == IR_EFFECT_NONE) *pve = IR_EFFECT_NONE;
		else if (eff == IR_EFFECT_RELEASED) *pve = IR_EFFECT_RELEASED;
		else *pve = decl->type == NODE_EXTERN_FN_DEC
				? IR_EFFECT_NONE : IR_EFFECT_ESCAPE;
	} else if ((args->flags & NODE_FLAG_VARARG_TYPED) && slot) {
		*pva = 1;
		*pve = last < fn->param_count ? sim[last] : IR_EFFECT_ESCAPE;
	}
}

static int fx_native_same (R2i *r, IRFn *fn, ASTNode *decl)
{
	uint32_t n = fn->param_count;
	ASTNode *args = r->ir->ast->nodes + decl->child;
	uint8_t *sim = arena_alloc(r->ir->arena, n ? n : 1);
	uint8_t pva = 0;
	uint8_t pve = IR_EFFECT_NONE;

	if (fn->effect_count > n) return 0;
	sim_params(r, fn, decl, sim, &pva, &pve);
	for (uint32_t i = 0; i < n; i++) {
		uint8_t actual = fn->has_effects && fn->param_effects
				&& i < fn->effect_count ? fn->param_effects[i]
				: IR_EFFECT_ESCAPE;

		if (actual != sim[i]) return 0;
	}
	if (!(args->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)))
		return !fn->has_vararg_effect;
	uint8_t actual_va = fn->has_vararg_effect ? fn->vararg_effect
			: IR_EFFECT_ESCAPE;

	return pva && actual_va == pve;
}

static int fx_syn_same (IRFn *fn, TypeId var_type)
{
	uint32_t n = fn->param_count;

	if (fn->effect_count > n || fn->has_vararg_effect) return 0;
	for (uint32_t i = 0; i < n; i++) {
		uint8_t pred = i == 0 && r2i_ptr_like(var_type)
				? IR_EFFECT_ESCAPE : IR_EFFECT_NONE;
		uint8_t actual = fn->has_effects && fn->param_effects
				&& i < fn->effect_count ? fn->param_effects[i]
				: IR_EFFECT_ESCAPE;

		if (actual != pred) return 0;
	}
	return 1;
}

void emit_fx (R2i *r, IRFn *fn, int vararg)
{
	r2i_printf(r, "// fx: %s", fn->sym);
	if (fn->has_effects && fn->param_effects) {
		for (uint32_t i = 0; i < fn->effect_count; i++)
			r2i_printf(r, " %u=%s", i, fx_effect_name(fn->param_effects[i]));
	}
	if (vararg || fn->has_vararg_effect) {
		uint8_t eff = fn->has_vararg_effect ? fn->vararg_effect
				: IR_EFFECT_ESCAPE;

		r2i_printf(r, " va=%s", fx_effect_name(eff));
	}
	r2i_printf(r, "\n");
}

static void r2i_make_fx (R2i *r, IRFn *fn, ASTNode *decl, int vararg)
{
	if (!fn || !fn->sym) return;
	if (!(fn->has_effects || vararg || fn->has_vararg_effect)) return;
	if (decl && fx_native_same(r, fn, decl)) return;
	emit_fx(r, fn, vararg);
}

static int ret_destroy_kept (R2i *r, IRFn *fn, uint32_t i)
{
	uint32_t sym = fn->ret_destroy_syms[i];
	uint32_t ret;
	TypeId t;
	uint32_t node;
	uint32_t dsym;

	if (sym == NO_SYMBOL || sym == 0 || sym >= r->ir->symtab->count) return 0;
	uint32_t id = r->ir->symtab->symbols[sym].ir_id;

	if (id >= r->ir->fn_count || !r->ir->fns[id].sym) return 0;
	if (fn->decl == NO_NODE || fn->decl >= r->ir->ast->count) return sym;
	ret = r->ir->ast->nodes[fn->decl].child;
	if (ret == NO_NODE) return sym;
	ret = r->ir->ast->nodes[ret].next_bro;
	if (ret == NO_NODE || i >= ast_ret_count(r->ir->ast, ret)) return sym;
	t = type_repr(r->ir->ast->nodes[ast_ret_at(r->ir->ast, ret, i)]
			.data_type);
	if (type_kind(t) == TK_PTR) t = type_repr(types[t].base);
	if (type_kind(t) != TK_CLASS) return sym;
	node = class_destroy_node(r->sema, t);
	if (node == NO_NODE) return sym;
	dsym = r->ir->ast->nodes[node].sym;
	return dsym == sym ? 0 : sym;
}

void r2i_make_ret_destroy (R2i *r, IRFn *fn)
{
	if (!fn || !fn->ret_destroy_syms) return;
	uint32_t n = fn->ret_count > 1 ? fn->ret_count : 1;
	int any = 0;

	for (uint32_t i = 0; i < n; i++)
		if (ret_destroy_kept(r, fn, i)) any = 1;
	if (!any) return;
	r2i_printf(r, "// ret-destroy: %s", fn->sym);
	for (uint32_t i = 0; i < n; i++) {
		uint32_t sym = ret_destroy_kept(r, fn, i);
		uint32_t id;

		if (!sym) continue;
		id = r->ir->symtab->symbols[sym].ir_id;
		r2i_printf(r, " %u=%s", i, r->ir->fns[id].sym);
	}
	r2i_printf(r, "\n");
}

void r2i_make_ret_alias (R2i *r, IRFn *fn)
{
	if (!fn || !fn->ret_alias_valid) return;
	TypeKind k = type_kind(type_repr(fn->ret_type));

	if (k != TK_PTR && k != TK_SLICE) return;
	r2i_printf(r, "// ret-alias: %s %u\n", fn->sym,
			(unsigned)fn->ret_alias_arg);
}

static void r2i_make_syn_fx (R2i *r, IRFn *fn, TypeId var_type)
{
	if (!fn || !fn->sym) return;
	if (!(fn->has_effects || fn->has_vararg_effect)) return;
	if (fx_syn_same(fn, var_type)) return;
	emit_fx(r, fn, 0);
}

void r2i_make_syn_meta (R2i *r, IRFn *fn, TypeId var_type)
{
	r2i_make_syn_fx(r, fn, var_type);
	r2i_make_ret_alias(r, fn);
	r2i_make_ret_destroy(r, fn);
}

static void r2i_make_fn_meta (R2i *r, ASTNode *n, IRFn *fn)
{
	if (!fn || (n->flags & NODE_FLAG_C_IMPORT)) return;
	ASTNode *args = r->ir->ast->nodes + n->child;
	int vararg = (args->flags & (NODE_FLAG_VARARG | NODE_FLAG_VARARG_TYPED)) != 0;

	r2i_make_fx(r, fn, n, vararg);
	r2i_make_ret_alias(r, fn);
	r2i_make_ret_destroy(r, fn);
}

void r2i_make_fn (R2i *r, ASTNode *n, int is_extern)
{
	Symbol *sym = r->ir->symtab->symbols + n->sym;
	IRFn *fn = r->ir->fns + sym->ir_id;
	ASTNode *args = r->ir->ast->nodes + n->child;
	ASTNode *ret = r->ir->ast->nodes + args->next_bro;

	int cimp = (n->flags & NODE_FLAG_C_IMPORT) != 0;

	if (n->flags & NODE_FLAG_EXPORT)
		r2i_printf(r, "export fn %s (", fn->sym);
	else if (is_extern && cimp)
		r2i_printf(r, "pub extern fn %.*s (", (int)n->len, n->str);
	else if (is_extern)
		r2i_printf(r, "pub extern fn %s (", fn->sym);
	else r2i_printf(r, "pub fn %s (", fn->sym);
	r2i_make_params(r, args, fn);
	r2i_printf(r, ")");
	r2i_make_ret(r, ret, fn);
	r2i_printf(r, ";\n");
	r2i_make_fn_meta(r, n, fn);
	r2i_printf(r, "\n");
}

void r2i_make_global (R2i *r, ASTNode *n, int is_extern)
{
	Symbol *sym = r->ir->symtab->symbols + n->sym;
	IRGlobal *g = r->ir->globals + sym->ir_id;
	const char *kind = n->type == NODE_ARR_DEC ? "arr" : "var";

	if (g->owns_heap && g->release_sym && strcmp(g->release_sym, "free") != 0)
		r2i_printf(r, "// release: %s %s\n", g->sym, g->release_sym);
	if (g->owns_heap) r2i_printf(r, "// owns-heap: %s\n", g->sym);
	if (n->flags & NODE_FLAG_EXPORT)
		r2i_printf(r, "export %s %s : ", kind, g->sym);
	else if (is_extern && (n->flags & NODE_FLAG_C_IMPORT))
		r2i_printf(r, "pub extern %s %.*s : ", kind, (int)n->len, n->str);
	else if (is_extern)
		r2i_printf(r, "pub extern %s %s : ", kind, g->sym);
	else r2i_printf(r, "pub %s %s : ", kind, g->sym);
	r2i_print_type(r, n->data_type);
	r2i_printf(r, ";\n\n");
}

void r2i_make_method (R2i *r, ASTNode *n)
{
	ASTNode *args = r->ir->ast->nodes + n->child;
	ASTNode *ret = r->ir->ast->nodes + args->next_bro;
	Symbol *sym = r->ir->symtab->symbols + n->sym;
	IRFn *fn = sym->ir_id != NO_REG && sym->ir_id < r->ir->fn_count
			? r->ir->fns + sym->ir_id : NULL;

	r2i_indent(r, 1);
	if (n->op != OP_NONE) r2i_printf(r, "op %s (", op_spelling(n->op));
	else if (n->flags & NODE_FLAG_INIT) r2i_printf(r, "init (");
	else if (n->flags & NODE_FLAG_DESTROY) r2i_printf(r, "destroy (");
	else {
		if (n->flags & NODE_FLAG_PRIV) r2i_printf(r, "priv ");
		if (n->virt) r2i_printf(r, "virtual ");
		r2i_printf(r, "fn %.*s (", (int)n->len, n->str);
	}

	r2i_make_params(r, args, fn);
	r2i_printf(r, ")");
	if (!(n->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
		r2i_make_ret(r, ret, fn);
	r2i_printf(r, ";\n");
	r2i_make_fn_meta(r, n, fn);
}

void r2i_make_decl (R2i *r, ASTNode *n)
{
	switch (n->type)
	{
	case NODE_FN_DEC: r2i_make_fn(r, n, 0); return;
	case NODE_CLASS_DEC: r2i_make_class(r, n); return;
	case NODE_EXTERN_FN_DEC: r2i_make_fn(r, n, 1); return;
	case NODE_VAR_DEC: case NODE_ARR_DEC: r2i_make_global(r, n, 0); return;
	case NODE_EXTERN_VAR_DEC: r2i_make_global(r, n, 1); return;
	case NODE_STRUCT_DEC: r2i_make_struct(r, n); return;
	case NODE_ENUM_DEC: r2i_make_enum(r, n); return;
	case NODE_TYPE_DEC: r2i_make_alias(r, n, 0); return;
	case NODE_NEWTYPE_DEC: r2i_make_alias(r, n, 1); return;
	default: return;
	}
}

void r2i_make_decl_positions (R2i *r)
{
	AST *ast = r->ir->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (!(n->flags & NODE_FLAG_PUB) || (n->flags & (NODE_FLAG_IMPORTED | NODE_FLAG_C_IMPORT))) continue;
		if (n->tmpl != NO_TMPL) continue;
		if (n->sym == NO_SYMBOL) continue;
		if (r->sema->table.symbols[n->sym].is_instance) continue;
		Symbol *s = r->ir->symtab->symbols + n->sym;
		const char *name = s->name;
		uint16_t len = 0;

		if (!name) continue;
		while (name[len] && name[len] != ' ' && name[len] != '('
				&& name[len] != ':' && name[len] != '{') len++;
		if (!len) continue;
		r2i_printf(r, "// decl-pos: %.*s=%u:%u\n", (int)len, name, (unsigned)n->line, (unsigned)n->col);
	}
}

void r2i_make_decls (R2i *r)
{
	AST *ast = r->ir->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		ASTNode *n = ast->nodes + idx;

		if (n->type == NODE_FN_DEC && n->tmpl != NO_TMPL) continue;
		if (n->sym != NO_SYMBOL && r->sema->table.symbols[n->sym].is_instance)
			continue;
		if ((n->flags & NODE_FLAG_PUB)
				&& !(n->flags & (NODE_FLAG_IMPORTED | NODE_FLAG_C_IMPORT)))
			r2i_make_decl(r, n);
	}
	for (uint32_t i = 0; i < r->ir->defer_count; i++) {
		IRDefer *df = r->ir->defers + i;

		if (!df->smart || df->syn_fn == NO_REG) continue;
		if (!r->ir->fns[df->fn].is_pub) continue;
		r2i_printf(r, "pub fn %s (%.*s : ", r->ir->fns[df->syn_fn].sym, (int)df->var_len, df->var_name);
		r2i_print_type(r, df->var_type);
		r2i_printf(r, ") : void;\n");
		r2i_make_syn_meta(r, r->ir->fns + df->syn_fn, df->var_type);
		r2i_printf(r, "\n");
	}
}



void r2i_make_init (R2i *r)
{
	if (r2i_has_init(r->ir))
		r2i_printf(r, "pub fn %s () : void;\n", r->ir->fns[r->ir->init_fn].sym);
	if (r->ir->destroy_fn == NO_REG) return;
	r2i_printf(r, "pub fn %s () : void;\n", r->ir->fns[r->ir->destroy_fn].sym);
}
