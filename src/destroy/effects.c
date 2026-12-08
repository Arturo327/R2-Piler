#include "destroy/destroy.h"
#include "ir/internal.h"

#include <string.h>

static uint32_t class_destroy_sym (Destroyer *d, TypeId cls)
{
	AST *ast = d->ir->ast;

	if (cls >= type_count || type_kind(cls) != TK_CLASS) return NO_SYMBOL;
	uint32_t decl = types[cls].decl;
	if (decl >= ast->count) return NO_SYMBOL;
	for (uint32_t m = ast->nodes[decl].child; m != NO_NODE; m = ast->nodes[m].next_bro) {
		ASTNode *fn = ast->nodes + m;

		if (fn->type == NODE_FN_DEC && (fn->flags & NODE_FLAG_DESTROY)
				&& fn->sym != NO_SYMBOL)
			return fn->sym;
	}
	return NO_SYMBOL;
}

static void set_self_effect (Destroyer *d, IRFn *fn, ASTNode *n)
{
	AST *ast = d->ir->ast;

	if (n->child == NO_NODE) return;
	uint32_t first = ast->nodes[n->child].child;
	int has_self = first != NO_NODE && (ast->nodes[first].flags & NODE_FLAG_SELF);

	if (!has_self && !(n->flags & NODE_FLAG_DESTROY)) return;
	uint32_t slot = 0;
	fn->effect_count = 1;
	if (has_self) {
		uint32_t ret = ast->nodes[n->child].next_bro;

		slot = (uint32_t)fn_uses_sret(d->ir, ret);
		if (slot >= fn->param_count) return;
		fn->effect_count = fn->param_count;
	}
	fn->param_effects = arena_alloc(d->ir->arena, fn->effect_count);
	memset(fn->param_effects, IR_EFFECT_ESCAPE, fn->effect_count);
	fn->has_effects = 1;
	if (n->flags & NODE_FLAG_INIT) {
		fn->destroy_sym = class_destroy_sym(d, d->sema->table.symbols[n->sym].owner);
		fn->param_effects[slot] = fn->destroy_sym == NO_SYMBOL
				? IR_EFFECT_NONE : IR_EFFECT_REINIT;
	} else if (n->flags & NODE_FLAG_DESTROY) {
		fn->param_effects[slot] = IR_EFFECT_DROPPED;
	} else {
		fn->param_effects[slot] = IR_EFFECT_NONE;
	}
}

void compute_effects (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (fn->decl == NO_NODE || fn->decl >= ir->ast->count) continue;
		ASTNode *n = ir->ast->nodes + fn->decl;

		if (n->type == NODE_FN_DEC && (n->flags & NODE_FLAG_METHOD))
			set_self_effect(d, fn, n);
	}
}