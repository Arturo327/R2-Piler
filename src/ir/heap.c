#include "ir/ir.h"
#include "ir/internal.h"

#include <string.h>

uint32_t ir_libc_fn (IR *ir, int is_free)
{
	uint32_t *slot = is_free ? &ir->fn_free : &ir->fn_malloc;
	TypeId ret = is_free ? TYPE_VOID : type_ptr_to(TYPE_VOID);
	IRFn fn = {0};

	if (*slot) return *slot;
	fn.name = is_free ? "free" : "malloc";
	fn.len = (uint16_t)(is_free ? 4 : 6);
	fn.sym = fn.name;
	fn.ret_type = ret;
	fn.param_count = 1;
	fn.is_extern = 1;
	fn.decl = NO_NODE;
	fn.has_effects = 1;
	fn.ret_effect = is_free ? IR_RET_NONE : IR_RET_RELEASE;
	fn.effect_count = 1;
	fn.param_effects = arena_alloc(ir->arena, sizeof(uint8_t));
	fn.param_effects[0] = is_free ? IR_EFFECT_RELEASED : IR_EFFECT_ESCAPE;
	*slot = push_fn(ir, &fn);
	return *slot;
}

void ir_resolve_allocator (IR *ir)
{
	if (ir->alloc_sym != NO_SYMBOL && ir->dealloc_sym != NO_SYMBOL) {
		Symbol *a = ir->symtab->symbols + ir->alloc_sym;
		Symbol *d = ir->symtab->symbols + ir->dealloc_sym;

		ir->alloc_fn = a->ir_id;
		ir->dealloc_fn = d->ir_id;
	} else if (ir->alloc_link && ir->dealloc_link) {
		for (uint32_t i = 0; i < ir->fn_count; i++)
			if (strcmp(ir->fns[i].sym, ir->alloc_link) == 0) {
				ir->alloc_fn = i;
				break;
			}
		for (uint32_t i = 0; i < ir->fn_count; i++)
			if (strcmp(ir->fns[i].sym, ir->dealloc_link) == 0) {
				ir->dealloc_fn = i;
				break;
			}
	}
	if (ir->alloc_fn == NO_REG || ir->dealloc_fn == NO_REG)
		ir->alloc_fn = ir->dealloc_fn = NO_REG;
}

static uint32_t new_dim_reg (IR *ir, ASTNode *n)
{
	uint32_t reg = gen_expr(ir, n);

	if (types[ir->reg_types[reg]].size < 8)
		reg = make_op(ir, IR_EXTEND, reg, NO_REG, TYPE_i64);
	return reg;
}

static uint32_t gen_new_ptr (IR *ir, ASTNode *n, uint32_t *lens)
{
	uint32_t custom = (n->flags & NODE_FLAG_CUSTOM_ALLOC) != 0;
	uint32_t dims = (uint32_t)n->u64;
	uint32_t node = custom ? ir->ast->nodes[n->child].next_bro : n->child;
	uint32_t ptr = NO_REG;
	uint32_t size = NO_REG;

	if (custom) ptr = gen_expr(ir, ir->ast->nodes + n->child);
	else {
		TypeId base = dims ? type_flat_element(n->data_type)
				: types[type_ptr_repr(n->data_type)].base;

		size = make_const(ir, types[base].size, TYPE_i64);
	}

	for (uint32_t d = 0; d < dims; d++) {
		lens[d] = new_dim_reg(ir, ir->ast->nodes + node);
		node = ir->ast->nodes[node].next_bro;
		if (!custom) size = make_op(ir, IR_MUL, size, lens[d], TYPE_i64);
	}
	if (custom) return ptr;

	make_arg(ir, size, 0);
	return make_call(ir, ir->alloc_fn != NO_REG ? ir->alloc_fn : ir_libc_fn(ir, 0), 1, type_ptr_to(TYPE_VOID));
}

uint32_t gen_new_desc (IR *ir, ASTNode *n)
{
	uint32_t idx = (uint32_t)(n - ir->ast->nodes);
	uint32_t dims = (uint32_t)n->u64;
	uint32_t lens[dims ? dims : 1];
	uint32_t off = 8;

	if (ir->desc_gen[idx] == ir->desc_epoch) return ir->desc[idx];
	uint32_t ptr = gen_new_ptr(ir, n, lens);
	uint32_t dst = new_struct_temp(ir, type_array_of(TYPE_u64, 1 + dims));
	make_str_ptr(ir, dst, ptr, type_ptr_to(type_flat_element(n->data_type)));
	for (uint32_t d = 0; d < dims; d++) {
		make_str_ptr(ir, add_offset(ir, dst, off), lens[d], TYPE_i64);
		off += 8;
	}
	ir->desc[idx] = dst;
	ir->desc_gen[idx] = ir->desc_epoch;
	return dst;
}

uint32_t gen_new (IR *ir, ASTNode *n)
{
	uint32_t idx = (uint32_t)(n - ir->ast->nodes);

	if (type_kind(n->data_type) == TK_SLICE)
		return make_ld_ptr(ir, gen_new_desc(ir, n),
				type_ptr_to(type_flat_element(n->data_type)));
	if (ir->desc_gen[idx] == ir->desc_epoch) return ir->desc[idx];

	uint32_t lens;
	uint32_t ptr = gen_new_ptr(ir, n, &lens);

	if (!(uint32_t)n->u64) {
		TypeId pr = type_ptr_repr(n->data_type);
		TypeId cls = pr == TYPE_ERROR ? TYPE_ERROR
				: type_canon(type_unconst_of(types[pr].base));

		if (cls != TYPE_ERROR && type_kind(cls) == TK_CLASS
				&& types[cls].has_vtable)
			ir_store_vptr(ir, ptr, cls);
	}
	ir->desc[idx] = ptr;
	ir->desc_gen[idx] = ir->desc_epoch;
	return ptr;
}

uint32_t gen_new_ctor (IR *ir, ASTNode *n)
{
	uint32_t ptr;

	if (n->flags & NODE_FLAG_CUSTOM_ALLOC) {
		ptr = gen_expr(ir, ir->ast->nodes + (uint32_t)n->u64);
	} else {
		TypeId base = types[type_ptr_repr(n->data_type)].base;
		uint32_t size = make_const(ir, types[base].size, TYPE_i64);

		make_arg(ir, size, 0);
		ptr = make_call(ir, ir->alloc_fn != NO_REG ? ir->alloc_fn : ir_libc_fn(ir, 0), 1, type_ptr_to(TYPE_VOID));
	}
	return gen_ctor_call(ir, n, ptr);
}

int destroy_has_self (IR *ir, uint32_t sym)
{
	uint32_t decl = ir->symtab->symbols[sym].decl;

	if (decl == NO_NODE) return 1;
	uint32_t args = ir->ast->nodes[decl].child;
	uint32_t first = ir->ast->nodes[args].child;

	return first != NO_NODE
			&& (ir->ast->nodes[first].flags & NODE_FLAG_SELF) != 0;
}

static TypeId class_of_ptr_node (ASTNode *n)
{
	TypeId pr = type_ptr_repr(n->data_type);

	if (pr == TYPE_ERROR || type_kind(pr) != TK_PTR) return TYPE_ERROR;
	TypeId cls = type_canon(type_unconst_of(types[pr].base));

	if (cls >= type_count || type_kind(cls) != TK_CLASS) return TYPE_ERROR;
	return cls;
}

static void gen_destroy_call (IR *ir, uint32_t sym, uint32_t ptr, TypeId cls)
{
	if (ir_make_dyn_destroy(ir, ptr, cls, IR_ORIGIN_DYN_DESTROY)) return;
	if (sym == NO_SYMBOL) return;
	make_arg(ir, ptr, 0);
	make_call(ir, ir->symtab->symbols[sym].ir_id, 1, TYPE_VOID);
}

static uint32_t destructor_ptr (IR *ir, ASTNode *n, uint32_t ptr, uint32_t sym)
{
	uint32_t off;
	TypeId pr = type_ptr_repr(n->data_type);

	if (sym == NO_SYMBOL || pr == TYPE_ERROR) return ptr;
	TypeId cls = type_canon(type_unconst_of(types[pr].base));
	Symbol *fn = ir->symtab->symbols + sym;

	if (!type_class_offset(cls, fn->owner, &off) || !off) return ptr;
	return make_op(ir, IR_ADD, ptr, make_const(ir, off, TYPE_i64), TYPE_i64);
}

void gen_delete (IR *ir, ASTNode *n)
{
	uint32_t child = n->child;

	if (n->flags & NODE_FLAG_CUSTOM_ALLOC) {
		TypeId sig = types[type_ptr_repr(ir->ast->nodes[child].data_type)].base;
		uint32_t callee = gen_expr(ir, ir->ast->nodes + child);

		child = ir->ast->nodes[child].next_bro;
		uint32_t from = ir->instr_count;
		uint32_t ptr = gen_expr(ir, ir->ast->nodes + child);
		for (uint32_t i = from; i < ir->instr_count; i++)
			ir->origins[i] = IR_ORIGIN_LIFECYCLE_TARGET;
		ASTNode *operand = ir->ast->nodes + child;

		gen_destroy_call(ir, n->sym, destructor_ptr(ir, operand, ptr, n->sym), class_of_ptr_node(operand));
		make_arg(ir, ptr, 0);
		make_call_ind(ir, callee, sig, 1, TYPE_VOID);
		return;
	}
	uint32_t from = ir->instr_count;
	uint32_t ptr = gen_expr(ir, ir->ast->nodes + child);
	for (uint32_t i = from; i < ir->instr_count; i++)
		ir->origins[i] = IR_ORIGIN_LIFECYCLE_TARGET;
	ASTNode *operand = ir->ast->nodes + child;

	gen_destroy_call(ir, n->sym, destructor_ptr(ir, operand, ptr, n->sym), class_of_ptr_node(operand));
	make_arg(ir, ptr, 0);
	make_call(ir, ir->dealloc_fn != NO_REG ? ir->dealloc_fn : ir_libc_fn(ir, 1), 1, TYPE_VOID);
}
