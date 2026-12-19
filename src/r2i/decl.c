#include "r2i/internal.h"
#include "ir/internal.h"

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

void r2i_make_fn (R2i *r, ASTNode *n, int is_extern)
{
	Symbol *sym = r->ir->symtab->symbols + n->sym;
	IRFn *fn = r->ir->fns + sym->ir_id;
	ASTNode *args = r->ir->ast->nodes + n->child;
	ASTNode *ret = r->ir->ast->nodes + args->next_bro;

	if (n->flags & NODE_FLAG_EXPORT)
		r2i_printf(r, "export fn %s (", fn->sym);
	else if (is_extern)
		r2i_printf(r, "pub extern fn %s (", fn->sym);
	else r2i_printf(r, "pub fn %s (", fn->sym);
	r2i_make_params(r, args, fn);
	r2i_printf(r, ")");
	r2i_make_ret(r, ret, fn);
	r2i_printf(r, ";\n\n");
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
		if (n->sym == NO_SYMBOL) continue;
		Symbol *s = r->ir->symtab->symbols + n->sym;
		const char *name = s->name;
		uint16_t len = 0;

		if (!name) continue;
		while (name[len] && name[len] != ' ' && name[len] != '('
				&& name[len] != ':' && name[len] != '{') len++;
		if (!len) continue;
		r2i_printf(r, "// decl-pos: %.*s=%u:%u\n", (int)len, name,
				(unsigned)n->line, (unsigned)n->col);
	}
}

void r2i_make_decls (R2i *r)
{
	AST *ast = r->ir->ast;

	for (uint32_t idx = ast->nodes[0].child; idx != NO_NODE;
			idx = ast->nodes[idx].next_bro) {
		if ((ast->nodes[idx].flags & NODE_FLAG_PUB)
				&& !(ast->nodes[idx].flags & (NODE_FLAG_IMPORTED | NODE_FLAG_C_IMPORT)))
			r2i_make_decl(r, ast->nodes + idx);
	}
	for (uint32_t i = 0; i < r->ir->defer_count; i++) {
		IRDefer *df = r->ir->defers + i;

		if (!df->smart || df->syn_fn == NO_REG) continue;
		if (!r->ir->fns[df->fn].is_pub) continue;
		r2i_printf(r, "pub fn %s (%.*s : ", r->ir->fns[df->syn_fn].sym,
				(int)df->var_len, df->var_name);
		r2i_print_type(r, df->var_type);
		r2i_printf(r, ") : void;\n\n");
	}
}

void r2i_make_init (R2i *r)
{
	if (r2i_has_init(r->ir))
		r2i_printf(r, "pub fn %s () : void;\n", r->ir->fns[r->ir->init_fn].sym);
	if (r->ir->destroy_fn == NO_REG) return;
	r2i_printf(r, "pub fn %s () : void;\n", r->ir->fns[r->ir->destroy_fn].sym);
}
