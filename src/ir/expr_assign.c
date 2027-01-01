#include "ir/ir.h"
#include "ir/internal.h"

static int mentions_sym (IR *ir, uint32_t idx, uint32_t sym)
{
	ASTNode *n = ir->ast->nodes + idx;

	if (n->type == NODE_ID && n->sym == sym) return 1;
	if (n->type == NODE_FN_CALL && (n->flags & NODE_FLAG_INDIRECT)
			&& mentions_sym(ir, (uint32_t)n->u64, sym)) return 1;
	for (uint32_t k = n->child; k != NO_NODE; k = ir->ast->nodes[k].next_bro) {
		if (mentions_sym(ir, k, sym)) return 1;
	}
	return 0;
}

static int dest_is_private (IR *ir, ASTNode *lhs)
{
	uint32_t root = agg_root_sym(ir->ast, (uint32_t)(lhs - ir->ast->nodes));
	uint32_t call = lhs->next_bro;

	if (root == NO_SYMBOL || ir->ast->nodes[call].type != NODE_FN_CALL) return 0;
	Symbol *s = ir->symtab->symbols + root;
	if (s->kind != SYMBOL_VAR || !s->depth || s->is_static || s->escaped) return 0;
	if (struct_is_small(lhs->data_type)) return 0;
	return !mentions_sym(ir, call, root);
}

static uint32_t assign_slice_param (IR *ir, ASTNode *lhs, ASTNode *rhs)
{
	Symbol *s = ir->symtab->symbols + lhs->sym;
	TypeId type = lhs->data_type;
	uint32_t tmp = new_struct_temp(ir, type);
	uint32_t src = gen_slice_desc(ir, tmp, rhs, type);
	TypeId level = type;
	int dyn = 0;

	while (type_kind(level) == TK_ARRAY || type_kind(level) == TK_SLICE) {
		if (type_kind(level) == TK_SLICE) {
			uint32_t off = (uint64_t)8 * (uint32_t)(dyn + 1);
			uint32_t len = make_ld_ptr(ir, add_offset(ir, tmp, off), TYPE_i64);

			make_move(ir, s->ir_dims[dyn++], len, TYPE_i64);
		}
		level = types[level].base;
	}
	make_move(ir, s->ir_id, src, type_ptr_to(type_flat_element(type)));
	return src;
}

static uint32_t gen_inherited_op_call (IR *ir, Symbol *ms, uint32_t dst_b, uint32_t tmp_b, TypeId owner)
{
	uint32_t n8 = struct_eightbytes(owner);
	uint32_t words[2] = { NO_REG, NO_REG };

	if (n8) pack_struct(ir, tmp_b, owner, words);
	uint32_t argc = 1;
	make_arg(ir, dst_b, 0);
	if (n8) {
		for (uint32_t i = 0; i < n8; i++)
			make_arg(ir, words[i], argc++);
	} else make_arg(ir, tmp_b, argc++);
	ASTNode *mn = ir->ast->nodes + ms->decl;
	uint32_t ret = ir->ast->nodes[mn->child].next_bro;
	TypeId rtype = ir->ast->nodes[ret].data_type;

	return make_call(ir, ms->ir_id, (uint16_t)argc, rtype == TYPE_VOID ? TYPE_VOID : rtype);
}

static void gen_inherited_op_copy (IR *ir, TypeId cls, TypeId owner, uint32_t base_off, uint32_t dst_d, uint32_t src_d)
{
	uint32_t lo = base_off;
	uint32_t hi = base_off + types[owner].size;

	for (uint16_t i = 0; i < types[cls].field_count; i++) {
		const StructField *f = types[cls].fields + i;

		if (f->hidden) continue;
		if (f->offset >= lo && f->offset < hi) continue;
		uint32_t da = add_offset(ir, dst_d, f->offset);
		uint32_t sa = add_offset(ir, src_d, f->offset);

		if (type_is_struct_like(f->type) || type_kind(f->type) == TK_ARRAY)
			gen_copy(ir, da, sa, f->type);
		else make_str_ptr(ir, da, make_ld_ptr(ir, sa, f->type), f->type);
	}
}

static uint32_t gen_inherited_op_assign (IR *ir, ASTNode *n)
{
	ASTNode *lhs = ir->ast->nodes + n->child;
	ASTNode *rhs = ir->ast->nodes + lhs->next_bro;
	Symbol *ms = ir->symtab->symbols + n->sym;
	TypeId cls = type_canon(type_unconst_of(lhs->data_type));
	TypeId owner = (TypeId)ms->owner;
	uint32_t off = 0;

	if (!type_class_offset(cls, owner, &off)) off = 0;
	uint32_t dst_d = gen_expr(ir, lhs);
	uint32_t src_d = gen_expr(ir, rhs);
	uint32_t dst_b = add_offset(ir, dst_d, off);
	uint32_t tmp_b = new_struct_temp(ir, owner);

	gen_copy(ir, tmp_b, add_offset(ir, src_d, off), owner);
	uint32_t result = gen_inherited_op_call(ir, ms, dst_b, tmp_b, owner);

	gen_inherited_op_copy(ir, cls, owner, off, dst_d, src_d);
	return result;
}

uint32_t gen_assign (IR *ir, ASTNode *n)
{
	ASTNode *lhs = ir->ast->nodes + n->child;
	Symbol *sym = lhs->type == NODE_ID ? ir->symtab->symbols + lhs->sym : NULL;
	int view = sym && sym->view;

	if (n->op == 1 && n->sym != NO_SYMBOL) return gen_inherited_op_assign(ir, n);
	if ((lhs->type == NODE_DOT || lhs->type == NODE_ID)
			&& (type_dyn_rank(lhs->data_type) > 0 || view)) {
		ASTNode *rhs = ir->ast->nodes + lhs->next_bro;

		if (sym && sym->ir_dims)
			return assign_slice_param(ir, lhs, rhs);
		uint32_t dst;
		if (lhs->type == NODE_DOT) dst = gen_lvalue_addr(ir, lhs);
		else if (!sym->depth || sym->is_static) {
			dst = new_reg(ir, TYPE_i64);
			make_addr_global(ir, dst, sym->ir_id, sym->type);
		} else dst = local_storage_addr(ir, sym, sym->type);
		return gen_slice_desc(ir, dst, rhs, lhs->data_type);
	}

	if (lhs->flags & NODE_FLAG_BITFIELD) {
		const StructField *f = find_field(ir->ast->nodes[lhs->child].data_type, lhs->str, lhs->len);
		uint32_t addr = gen_field_addr(ir, lhs);
		uint32_t val = gen_expr(ir, ir->ast->nodes + lhs->next_bro);

		return gen_bitfield_store(ir, addr, f, val);
	}

	if (type_is_struct_like(lhs->data_type)) {
		uint32_t dst = gen_expr(ir, lhs);
		gen_struct_into(ir, dst, lhs->next_bro, lhs->data_type, dest_is_private(ir, lhs));
		return dst;
	}

	uint32_t addr = gen_lvalue_addr(ir, lhs);
	uint32_t val = gen_expr(ir, ir->ast->nodes + lhs->next_bro);

	if (addr != NO_REG) {
		make_str_ptr(ir, addr, val, lhs->data_type);
		return val;
	}

	Symbol *s = ir->symtab->symbols + lhs->sym;
	store_var(ir, s, val);
	return val;
}

static uint32_t gen_target_addr (IR *ir, ASTNode *t)
{
	uint32_t addr = gen_lvalue_addr(ir, t);

	if (addr != NO_REG) return addr;

	Symbol *s = ir->symtab->symbols + t->sym;
	if (!s->depth || s->is_static) {
		uint32_t dst = new_reg(ir, TYPE_i64);

		make_addr_global(ir, dst, s->ir_id, s->type);
		return dst;
	}
	return local_storage_addr(ir, s, s->type);
}

static uint32_t convert_value (IR *ir, uint32_t val, TypeId from, TypeId to)
{
	if (from == to) return val;
	if (type_is_float(from) || type_is_float(to))
		return make_op(ir, IR_CVT, val, NO_REG, to);
	if (types[from].size == 8 && types[to].size == 8) {
		ir->reg_types[val] = to;
		return val;
	}
	return make_op(ir, IR_EXTEND, val, NO_REG, to);
}

static void gen_multi_store (IR *ir, uint32_t target, uint32_t at, TypeId type)
{
	ASTNode *t = ir->ast->nodes + target;
	TypeId dst = t->data_type;

	if (t->type == NODE_VAR_DEC || t->type == NODE_ARR_DEC) gen_var_dec(ir, t);
	if (type_is_aggregate(dst)) {
		gen_copy(ir, gen_target_addr(ir, t), at, dst);
		return;
	}

	if (t->type == NODE_ID) {
		Symbol *s = ir->symtab->symbols + t->sym;

		if (s->view) {
			TypeId desc = type_array_of(TYPE_u64,
					(uint32_t)type_dyn_rank(dst) + 1u);

			gen_copy(ir, local_storage_addr(ir, s, dst), at, desc);
			return;
		}
	}
	uint32_t val = convert_value(ir, make_ld_ptr(ir, at, type), type, dst);
	uint32_t addr = gen_lvalue_addr(ir, t);

	if (addr != NO_REG) {
		make_str_ptr(ir, addr, val, dst);
		return;
	}
	Symbol *s = ir->symtab->symbols + t->sym;
	store_var(ir, s, val);
}

void gen_multi_assign (IR *ir, ASTNode *n)
{
	uint32_t rhs = n->child;

	while (ir->ast->nodes[rhs].next_bro != NO_NODE)
		rhs = ir->ast->nodes[rhs].next_bro;

	uint32_t count = call_ret_count(ir, ir->ast->nodes + rhs);
	uint32_t buf = gen_call(ir, ir->ast->nodes + rhs, NO_REG);
	uint32_t target = n->child;
	uint32_t i = 0;

	while (target != rhs) {
		uint32_t next = ir->ast->nodes[target].next_bro;

		if (i < count)
			gen_multi_store(ir, target, add_offset(ir, buf, call_ret_off(ir, ir->ast->nodes + rhs, i)),
					call_ret_type(ir, ir->ast->nodes + rhs, i));
		target = next;
		i++;
	}
}
