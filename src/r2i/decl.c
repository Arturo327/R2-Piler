#include "r2i/internal.h"
#include "ir/internal.h"

#include "parser/operators.h"

static void r2i_make_param (R2i *r, ASTNode *n, int variadic)
{
	if (n->str) r2i_printf(r, "%.*s", (int)n->len, n->str);
	if (n->flags & NODE_FLAG_SELF) return;
	if (n->str) r2i_printf(r, " : ");
	if (n->flags & NODE_FLAG_REF_LOWERED) {
		r2i_printf(r, "&");
		r2i_print_type(r, types[n->data_type].base);
	} else if (variadic) {
		r2i_printf(r, "...");
		r2i_print_type(r, types[n->data_type].base);
	} else {
		r2i_print_type(r, n->data_type);
	}
	if (n->child != NO_NODE) {
		r2i_printf(r, " = ");
		r2i_print_expr(r, n->child);
	}
}

static void r2i_make_params (R2i *r, ASTNode *args)
{
	int typed = (args->flags & NODE_FLAG_VARARG_TYPED) != 0;
	uint32_t p = args->child;
	int first = 1;

	while (p != NO_NODE) {
		ASTNode *n = r->ir->ast->nodes + p;
		int variadic = typed && n->next_bro == NO_NODE;

		if (!first) r2i_printf(r, ", ");
		first = 0;
		r2i_make_param(r, n, variadic);
		p = n->next_bro;
	}
	if (args->flags & NODE_FLAG_VARARG) {
		if (!first) r2i_printf(r, ", ");
		r2i_printf(r, "...");
	}
}

static void r2i_make_ret (R2i *r, ASTNode *ret)
{
	r2i_printf(r, " : ");
	r2i_print_type(r, ret->data_type);
	for (uint32_t item = ret->child; item != NO_NODE;
			item = r->ir->ast->nodes[item].next_bro) {
		r2i_printf(r, ", ");
		r2i_print_type(r, r->ir->ast->nodes[item].data_type);
	}
}

static const char *eff_name (uint8_t e)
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

static const char *ret_name (uint8_t e)
{
	switch (e)
	{
	case IR_RET_FREE: return "free";
	case IR_RET_DELETE: return "delete";
	case IR_RET_DROP: return "drop";
	default: return "none";
	}
}

static void r2i_make_effects (R2i *r, IRFn *fn, ASTNode *args, ASTNode *ret, int depth)
{
	int typed = (args->flags & NODE_FLAG_VARARG_TYPED) != 0;
	uint32_t slot = (uint32_t)fn_uses_sret(r->ir, (uint32_t)(ret - r->ir->ast->nodes));

	if (!fn->has_effects) return;
	r2i_indent(r, depth);
	r2i_printf(r, "// effects");
	for (uint32_t p = args->child; p != NO_NODE; p = r->ir->ast->nodes[p].next_bro) {
		ASTNode *n = r->ir->ast->nodes + p;
		uint8_t eff = slot < fn->effect_count ? fn->param_effects[slot] : IR_EFFECT_NONE;
		int vararg = typed && n->next_bro == NO_NODE;

		if (vararg) r2i_printf(r, " -vararg=%s", eff_name(eff));
		else if (n->str) r2i_printf(r, " %.*s=%s", (int)n->len, n->str, eff_name(eff));
		slot += struct_eightbytes(n->data_type) ? struct_eightbytes(n->data_type)
				: 1u + (uint32_t)type_dyn_rank(n->data_type);
	}
	if ((args->flags & NODE_FLAG_VARARG) && !typed) {
		if (fn->has_vararg_effect)
			r2i_printf(r, " -vararg=%s", eff_name(fn->vararg_effect));
		else r2i_printf(r, " -vararg=unknown");
	}
	if (fn->ret_count > 1) {
		for (uint32_t i = 0; i < fn->ret_count; i++)
			r2i_printf(r, " -ret%u=%s", i, ret_name(fn->ret_effects[i]));
	} else {
		r2i_printf(r, " -ret=%s", ret_name(fn->ret_effect));
	}
	r2i_printf(r, "\n");
}

void r2i_make_fn (R2i *r, ASTNode *n, int is_extern)
{
	Symbol *sym = r->ir->symtab->symbols + n->sym;
	IRFn *fn = r->ir->fns + sym->ir_id;
	ASTNode *args = r->ir->ast->nodes + n->child;
	ASTNode *ret = r->ir->ast->nodes + args->next_bro;

	r2i_make_effects(r, fn, args, ret, 0);
	if (n->flags & NODE_FLAG_EXPORT)
		r2i_printf(r, "export fn %s (", fn->sym);
	else if (is_extern)
		r2i_printf(r, "pub extern fn %s (", fn->sym);
	else r2i_printf(r, "pub fn %s (", fn->sym);
	r2i_make_params(r, args);
	r2i_printf(r, ")");
	r2i_make_ret(r, ret);
	r2i_printf(r, ";\n\n");
}

void r2i_make_global (R2i *r, ASTNode *n, int is_extern)
{
	Symbol *sym = r->ir->symtab->symbols + n->sym;
	IRGlobal *g = r->ir->globals + sym->ir_id;
	const char *kind = n->type == NODE_ARR_DEC ? "arr" : "var";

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

	if (sym->ir_id != NO_REG && sym->ir_id < r->ir->fn_count)
		r2i_make_effects(r, r->ir->fns + sym->ir_id, args, ret, 1);
	r2i_indent(r, 1);
	if (n->op != OP_NONE) r2i_printf(r, "op %s (", op_spelling(n->op));
	else if (n->flags & NODE_FLAG_INIT) r2i_printf(r, "init (");
	else if (n->flags & NODE_FLAG_DESTROY) r2i_printf(r, "destroy (");
	else r2i_printf(r, "fn %.*s (", (int)n->len, n->str);

	r2i_make_params(r, args);
	r2i_printf(r, ")");
	if (!(n->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
		r2i_make_ret(r, ret);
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
}

void r2i_make_init (R2i *r)
{
	if (r2i_has_init(r->ir))
		r2i_printf(r, "// effects -ret=none\npub fn %s () : void;\n",
				r->ir->fns[r->ir->init_fn].sym);
	if (r->ir->destroy_fn == NO_REG) return;
	r2i_printf(r, "// effects -ret=none\npub fn %s () : void;\n",
			r->ir->fns[r->ir->destroy_fn].sym);
}
