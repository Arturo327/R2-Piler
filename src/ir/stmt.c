#include "ir/ir.h"
#include "ir/internal.h"
#include "mangle/mangle.h"

#include <stdio.h>
#include <string.h>

static void gen_stmt (IR *ir, ASTNode *n);
static void gen_block (IR *ir, ASTNode *parent);
static void gen_block_body (IR *ir, ASTNode *parent);
static uint32_t dw_scope_begin (IR *ir);
static void dw_scope_end (IR *ir, uint32_t saved);

static void defer_push (IR *ir, uint32_t id)
{
	if (ir->defer_depth == ir->defer_stack_cap) {
		uint32_t old_cap = ir->defer_stack_cap;

		ir->defer_stack_cap = old_cap ? old_cap << 1 : 8;
		ir->defer_stack = arena_realloc(ir->arena, ir->defer_stack,
				old_cap * sizeof(uint32_t), ir->defer_stack_cap * sizeof(uint32_t));
	}
	ir->defer_stack[ir->defer_depth++] = id;
}

static void defer_anchor (IR *ir, uint32_t id)
{
	IRInstr i = { .dst = NO_REG, .src1 = NO_REG, .src2 = NO_REG };

	i.op = IR_NOP;
	push_instr_origin(ir, &i, IR_ORIGIN_DEFER_ANCHOR, id);
}

static const char *defer_direct_release (IR *ir, ASTNode *n, uint32_t xsym)
{
	uint32_t body = (uint32_t)n->u64;
	ASTNode *b;

	if (body == NO_NODE) return NULL;
	b = ir->ast->nodes + body;
	if (b->type == NODE_BLOCK) {
		uint32_t only = b->child;

		if (only == NO_NODE || ir->ast->nodes[only].next_bro != NO_NODE) return NULL;
		body = only;
		b = ir->ast->nodes + body;
	}
	if (b->type != NODE_FN_CALL || (b->flags & NODE_FLAG_INDIRECT)) return NULL;
	if (b->sym == NO_SYMBOL || b->child == NO_NODE) return NULL;
	if (ir->ast->nodes[b->child].next_bro != NO_NODE) return NULL;
	ASTNode *arg = ir->ast->nodes + b->child;

	while (arg->type == NODE_CAST && arg->child != NO_NODE)
		arg = ir->ast->nodes + arg->child;
	if (arg->type != NODE_ID || arg->sym != xsym) return NULL;
	Symbol *cs = ir->symtab->symbols + b->sym;

	if (cs->kind != SYMBOL_FN || cs->ir_id >= ir->fn_count) return NULL;
	return ir->fns[cs->ir_id].sym;
}

static uint32_t defer_root_sym (IR *ir, uint32_t node, int64_t *off, TypeId *type)
{
	ASTNode *n = ir->ast->nodes + node;

	if (n->type == NODE_ID) {
		*type = ir->symtab->symbols[n->sym].type;
		return n->sym;
	}
	if (n->type == NODE_CAST) return defer_root_sym(ir, n->child, off, type);
	uint32_t root = defer_root_sym(ir, n->child, off, type);
	TypeId t = type_repr(*type);
	TypeId cur = type_repr(t);

	if (n->type == NODE_DEREF) {
		if (type_kind(cur) == TK_PTR) *type = types[cur].base;
		return root;
	}

	if (n->type == NODE_DOT) {
		while (type_kind(cur) == TK_PTR) cur = type_repr(types[cur].base);
		const StructField *f = find_field(cur, n->str, n->len);

		if (f) {
			*off += f->offset;
			*type = f->type;
		}
		return root;
	}
	TypeId elem = types[cur].base;

	for (uint32_t ix = ir->ast->nodes[n->child].next_bro; ix != NO_NODE;
			ix = ir->ast->nodes[ix].next_bro) {
		*off += (int64_t)ir->ast->nodes[ix].u64
				* (int64_t)types[type_repr(elem)].size;
		if (ir->ast->nodes[ix].next_bro != NO_NODE)
			elem = types[type_repr(elem)].base;
	}
	*type = elem;
	return root;
}

static void defer_cell_target (IR *ir, IRDefer *d, uint32_t tnode)
{
	int64_t off = 0;
	TypeId type = TYPE_VOID;
	uint32_t root = defer_root_sym(ir, tnode, &off, &type);
	Symbol *s = ir->symtab->symbols + root;
	uint32_t cur = tnode;
	uint32_t above = NO_NODE;
	ASTNode *cn = ir->ast->nodes + cur;

	d->cell_target = 1;
	d->var_reg = s->ir_id;
	d->var_name = s->name;
	d->var_len = s->len;
	d->var_type = type;
	d->var_off = off;
	d->direct_release = NULL;
	uint8_t space = 0;
	while (cn->type == NODE_DOT || cn->type == NODE_INDEX
			|| cn->type == NODE_CAST || cn->type == NODE_DEREF) {
		if (cn->type == NODE_DEREF) space = 1;
		if (cn->type != NODE_CAST) above = cur;
		cur = cn->child;
		cn = ir->ast->nodes + cur;
	}
	if (above != NO_NODE && ir->ast->nodes[above].type == NODE_INDEX
			&& type_kind(type_repr(s->type)) == TK_SLICE)
		d->var_space = 2;
	else d->var_space = space;
}

static uint32_t defer_new_slot (IR *ir, ASTNode *n)
{
	if (ir->defer_count == ir->defer_cap) {
		uint32_t old_cap = ir->defer_cap;

		ir->defer_cap = old_cap ? old_cap << 1 : 8;
		ir->defers = arena_realloc(ir->arena, ir->defers,
				old_cap * sizeof(IRDefer), ir->defer_cap * sizeof(IRDefer));
	}
	uint32_t id = ir->defer_count++;
	IRDefer *d = ir->defers + id;

	d->fn = ir->cur_fn;
	d->node = (uint32_t)(n - ir->ast->nodes);
	d->smart = n->child != NO_NODE;
	d->var_reg = NO_REG;
	d->syn_fn = NO_REG;
	d->var_name = NULL;
	d->direct_release = NULL;
	d->var_type = TYPE_VOID;
	d->var_len = 0;
	d->line = n->line;
	d->col = n->col;
	d->ret_slot = 0;
	d->returns_value = 0;
	d->body_releases = 0;
	d->body_drops = 0;
	d->body_escapes = 0;
	d->ret_owned_seen = 0;
	d->ret_borrowed_seen = 0;
	d->warned = 0;
	d->fired = 0;
	d->snap_seen = 0;
	d->cell_target = 0;
	d->var_space = 0;
	d->var_off = 0;
	d->conditional = 0;
	d->early_exec = 0;
	d->count_reg = NO_REG;
	d->new_pre = 0;
	d->arm_global = NO_REG;
	d->snap_id = NO_REG;
	return id;
}

static void defer_smart_target (IR *ir, IRDefer *d, ASTNode *n)
{
	uint32_t tnode = n->child;
	ASTNode *t = ir->ast->nodes + tnode;

	while (t->type == NODE_CAST && t->child != NO_NODE) {
		tnode = t->child;
		t = ir->ast->nodes + tnode;
	}
	if (t->type == NODE_ID) {
		Symbol *s = ir->symtab->symbols + t->sym;

		d->var_reg = s->ir_id;
		d->var_name = s->name;
		d->var_len = s->len;
		d->var_type = s->type;
		d->direct_release = defer_direct_release(ir, n, t->sym);
	} else {
		defer_cell_target(ir, d, tnode);
	}
}

static void defer_register (IR *ir, ASTNode *n)
{
	uint32_t id = defer_new_slot(ir, n);
	IRDefer *d = ir->defers + id;
	uint32_t after = ir->label_count++;

	if (d->smart) defer_smart_target(ir, d, n);
	make_jump(ir, IR_JMP, NO_REG, after);
	d->body_start = ir->instr_count;
	gen_stmt(ir, ir->ast->nodes + (uint32_t)n->u64);
	d->body_count = ir->instr_count - d->body_start;
	make_label(ir, after);
	ir->no_tail = 1;
	defer_push(ir, id);
}
static void gen_desc_dec (IR *ir, ASTNode *n, Symbol *s)
{
	uint32_t reg = new_reg(ir, s->view ? type_array_of(TYPE_u64,
			(uint32_t)type_dyn_rank(s->type) + 1u) : s->type);

	s->ir_id = reg;
	ir->addressed[reg] = 1;
	ir->no_tail = 1;
	if (n->child != NO_NODE)
		gen_slice_desc(ir, local_storage_addr(ir, s, s->type),
				ir->ast->nodes + n->child, s->type);
}

static void gen_struct_dec (IR *ir, ASTNode *n, Symbol *s)
{
	if (n->sym == ir->nrvo) {
		s->ir_id = ir->sret;
		if (n->child != NO_NODE)
			gen_struct_into(ir, ir->sret, n->child, s->type, 1);
		return;
	}
	uint32_t reg = new_reg(ir, s->type);

	s->ir_id = reg;
	ir->addressed[reg] = 1;
	ir->no_tail = 1;
	if (n->child != NO_NODE) {
		ir->scalarize = !s->escaped;
		gen_struct_into(ir, local_storage_addr(ir, s, s->type), n->child, s->type, 1);
		ir->scalarize = 0;
	}
}

static void gen_array_dec (IR *ir, ASTNode *n, Symbol *s)
{
	uint32_t reg = new_reg(ir, s->type);

	s->ir_id = reg;
	ir->addressed[reg] = 1;
	if (n->child != NO_NODE)
		gen_array_init(ir, local_storage_addr(ir, s, s->type), n->child, s->type, 1);
}

void gen_var_dec (IR *ir, ASTNode *n)
{
	if (n->flags & NODE_FLAG_STATIC) return;
	if (ir->dwarf) debug_var_decl(ir, n->sym);
	Symbol *s = ir->symtab->symbols + n->sym;
	if (s->view || type_dyn_rank(s->type) > 0 || type_kind(s->type) == TK_SLICE)
		gen_desc_dec(ir, n, s);
	else if (type_is_struct_like(s->type)) gen_struct_dec(ir, n, s);
	else if (type_kind(s->type) == TK_ARRAY) gen_array_dec(ir, n, s);
	else {
		uint32_t reg = n->child == NO_NODE ? new_reg(ir, s->type)
			: gen_expr(ir, ir->ast->nodes + n->child);
		s->ir_id = reg;
		if (s->addressed) ir->addressed[reg] = 1;
	}
}

static void gen_ret_slot (IR *ir, uint32_t dst, uint32_t val_idx, TypeId type)
{
	ASTNode *val = ir->ast->nodes + val_idx;

	if (type_dyn_rank(type) > 0) {
		gen_slice_desc(ir, dst, val, type);
		return;
	}
	if (type_is_struct_like(type)) {
		gen_struct_into(ir, dst, val_idx, type, 1);
		return;
	}
	make_str_ptr(ir, dst, gen_expr(ir, val), ret_slot_type(type));
}

static void gen_multi_return (IR *ir, ASTNode *n, uint32_t ret, uint32_t count)
{
	uint32_t val = n->child;
	uint32_t i = 0;

	while (val != NO_NODE && i < count) {
		uint32_t at = add_offset(ir, ir->sret, ret_off(ir, ret, i));

		gen_ret_slot(ir, at, val, ir->ast->nodes[ast_ret_at(ir->ast, ret, i)].data_type);
		val = ir->ast->nodes[val].next_bro;
		i++;
	}
}

static void gen_ret_regs (IR *ir, uint32_t val, TypeId type)
{
	uint32_t words[2];
	uint32_t src = gen_expr(ir, ir->ast->nodes + val);

	pack_struct(ir, src, type, words);
	for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
	make_ret2(ir, words[0], words[1], TYPE_u64);
}

static void gen_single_return (IR *ir, ASTNode *n, uint32_t ret)
{
	TypeId type = ir->ast->nodes[ret].data_type;
	ASTNode *val = ir->ast->nodes + n->child;

	if (ir->sret != NO_REG) {
		if (val->type == NODE_ID && val->sym == ir->nrvo) {
			for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
			make_ret(ir, NO_REG, TYPE_VOID);
			return;
		}
		if (type_dyn_rank(type) > 0)
			gen_slice_desc(ir, ir->sret, ir->ast->nodes + n->child, type);
		else gen_struct_into(ir, ir->sret, n->child, type, 1);
		for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
		make_ret(ir, NO_REG, TYPE_VOID);
		return;
	}
	if (struct_eightbytes(type)) {
		gen_ret_regs(ir, n->child, type);
		return;
	}
	uint32_t v = gen_expr(ir, ir->ast->nodes + n->child);

	for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
	make_ret(ir, v, ret_slot_type(type));
}

static uint32_t class_destroy_node_ir (IR *ir, TypeId cls)
{
	uint32_t decl = types[cls].decl;

	if (decl >= ir->ast->count) return NO_NODE;
	for (uint32_t m = ir->ast->nodes[decl].child; m != NO_NODE; m = ir->ast->nodes[m].next_bro) {
		ASTNode *d = ir->ast->nodes + m;

		if (d->type == NODE_FN_DEC && (d->flags & NODE_FLAG_DESTROY)
				&& d->sym != NO_SYMBOL) return m;
	}
	return NO_NODE;
}

static uint32_t find_base_destroy (IR *ir, TypeId owner)
{
	TypeId cur = type_canon(type_unconst_of(types[owner].parent));

	for (int depth = 0; depth < type_count && cur < type_count
			&& type_kind(cur) == TK_CLASS; depth++) {
		uint32_t bd = class_destroy_node_ir(ir, cur);

		if (bd != NO_NODE) return bd;
		cur = type_canon(type_unconst_of(types[cur].parent));
	}
	return NO_NODE;
}

static int base_destroy_self_arg (IR *ir, ASTNode *fn, ASTNode *base, TypeId owner, uint32_t bowner)
{
	uint32_t first = ir->ast->nodes[base->child].child;

	if (first == NO_NODE || !(ir->ast->nodes[first].flags & NODE_FLAG_SELF)) return 0;
	uint32_t selfp = ir->ast->nodes[fn->child].child;

	if (selfp == NO_NODE || !(ir->ast->nodes[selfp].flags & NODE_FLAG_SELF)) return -1;
	Symbol *sp = ir->symtab->symbols + ir->ast->nodes[selfp].sym;
	uint32_t ptr = sp->ir_id;
	uint32_t off;

	if (type_class_offset(owner, bowner, &off) && off)
		ptr = make_op(ir, IR_ADD, ptr, make_const(ir, off, TYPE_i64), TYPE_i64);
	make_arg(ir, ptr, 0);
	return 1;
}

static void gen_base_destroy (IR *ir)
{
	if (ir->cur_fn >= ir->fn_count) return;
	uint32_t decl = ir->fns[ir->cur_fn].decl;

	if (decl == NO_NODE || decl >= ir->ast->count) return;
	ASTNode *fn = ir->ast->nodes + decl;

	if (!(fn->flags & NODE_FLAG_DESTROY)) return;
	TypeId owner = ir->symtab->symbols[fn->sym].owner;
	uint32_t bd = find_base_destroy(ir, owner);

	if (bd == NO_NODE) return;
	ASTNode *base = ir->ast->nodes + bd;
	Symbol *bfn = ir->symtab->symbols + base->sym;
	int argc = base_destroy_self_arg(ir, fn, base, owner, bfn->owner);

	if (argc < 0) return;
	uint32_t at = ir->instr_count;

	make_call(ir, bfn->ir_id, (uint16_t)argc, TYPE_VOID);
	ir->origins[at] = IR_ORIGIN_BASE_DESTROY;
}

static void gen_return (IR *ir, ASTNode *n)
{
	uint32_t ret = ir->ret_node;
	uint32_t count = ret == NO_NODE ? 1 : ast_ret_count(ir->ast, ret);

	if (n->child == NO_NODE) {
		for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
		gen_base_destroy(ir);
		make_ret(ir, NO_REG, TYPE_VOID);
		return;
	}
	if (count > 1) {
		gen_multi_return(ir, n, ret, count);
		for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
		make_ret(ir, NO_REG, TYPE_VOID);
		return;
	}
	gen_single_return(ir, n, ret);
}

static void gen_scoped_body (IR *ir, ASTNode *n)
{
	uint32_t mark = ir->defer_depth;

	gen_stmt(ir, n);
	for (uint32_t d = ir->defer_depth; d > mark; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
	ir->defer_depth = mark;
}

static void gen_branch (IR *ir, uint32_t cond, uint32_t body, uint32_t end, int more)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t next = more ? ir->label_count++ : end;

	gen_jump_if(ir, nodes + cond, next, 0);
	gen_scoped_body(ir, nodes + body);
	if (!more) return;
	make_jump(ir, IR_JMP, NO_REG, end);
	make_label(ir, next);
}

static void gen_if (IR *ir, ASTNode *n)
{
	if (ir->use_select && gen_select(ir, n)) return;

	ASTNode *nodes = ir->ast->nodes;
	uint32_t cond = n->child;
	uint32_t body = nodes[cond].next_bro;
	uint32_t branch = nodes[body].next_bro;
	uint32_t end = ir->label_count++;

	gen_branch(ir, cond, body, end, branch != NO_NODE);
	while (branch != NO_NODE) {
		ASTNode *b = nodes + branch;
		int more = b->next_bro != NO_NODE;

		if (b->type == NODE_ELSE) gen_scoped_body(ir, nodes + b->child);
		else gen_branch(ir, b->child, nodes[b->child].next_bro, end, more);
		branch = b->next_bro;
	}
	make_label(ir, end);
}

static uint32_t push_loop (IR *ir, uint32_t break_label, uint32_t cont_label)
{
	if (ir->loop_count == ir->loop_cap) {
		uint32_t old_cap = ir->loop_cap;
		ir->loop_cap = old_cap ? old_cap << 1 : 8;
		ir->loops = arena_realloc(ir->arena, ir->loops,
				old_cap * sizeof(IRLoop), ir->loop_cap * sizeof(IRLoop));
	}

	uint32_t slot = ir->loop_count++;

	ir->loops[slot].break_label = break_label;
	ir->loops[slot].cont_label = cont_label;
	ir->loops[slot].defer_depth = ir->defer_depth;
	return slot;
}

static uint32_t gen_loop_target (IR *ir, uint32_t level, int cont)
{
	uint32_t slot = ir->loop_count - level;
	uint32_t *label = cont ? &ir->loops[slot].cont_label
			: &ir->loops[slot].break_label;

	if (*label == NO_LABEL) *label = ir->label_count++;
	return *label;
}

static void gen_loop_jump (IR *ir, ASTNode *n)
{
	int cont = n->type == NODE_CONTINUE;
	uint32_t target = gen_loop_target(ir, (uint32_t)n->u64, cont);
	uint32_t slot = ir->loop_count - (uint32_t)n->u64;

	for (uint32_t d = ir->defer_depth; d > ir->loops[slot].defer_depth; d--)
		defer_anchor(ir, ir->defer_stack[d - 1]);
	make_jump(ir, IR_JMP, NO_REG, target);
}

static void gen_while (IR *ir, ASTNode *n)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t body = nodes[n->child].next_bro;
	uint32_t els = nodes[body].next_bro;
	uint32_t l_body = ir->label_count++;
	uint32_t l_cond = ir->label_count++;
	uint32_t slot = push_loop(ir, NO_LABEL, l_cond);

	make_jump(ir, IR_JMP, NO_REG, l_cond);
	make_label(ir, l_body);
	gen_scoped_body(ir, nodes + body);
	make_label(ir, l_cond);
	gen_jump_if(ir, nodes + n->child, l_body, 1);

	uint32_t brk = ir->loops[slot].break_label;

	ir->loop_count--;
	if (els != NO_NODE) gen_scoped_body(ir, nodes + nodes[els].child);
	if (brk != NO_LABEL) make_label(ir, brk);
}

static void gen_do_while (IR *ir, ASTNode *n)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t body = nodes[n->child].next_bro;
	uint32_t els = nodes[body].next_bro;
	uint32_t l_body = ir->label_count++;
	uint32_t l_cond = ir->label_count++;
	uint32_t slot = push_loop(ir, NO_LABEL, l_cond);

	make_label(ir, l_body);
	gen_scoped_body(ir, nodes + body);
	make_label(ir, l_cond);
	gen_jump_if(ir, nodes + n->child, l_body, 1);

	uint32_t brk = ir->loops[slot].break_label;

	ir->loop_count--;
	if (els != NO_NODE) gen_scoped_body(ir, nodes + nodes[els].child);
	if (brk != NO_LABEL) make_label(ir, brk);
}

static void gen_for (IR *ir, ASTNode *n)
{
	ASTNode *nodes = ir->ast->nodes;
	ASTNode *cond = nodes + nodes[n->child].next_bro;
	ASTNode *updt = nodes + cond->next_bro;
	ASTNode *body = nodes + updt->next_bro;
	uint32_t els = body->next_bro;
	uint32_t l_body = ir->label_count++;
	uint32_t l_cond = ir->label_count++;
	uint32_t slot = push_loop(ir, NO_LABEL, NO_LABEL);
	uint32_t saved = NO_REG;

	if (ir->dwarf) saved = dw_scope_begin(ir);
	gen_stmt(ir, nodes + n->child);
	if (cond->type != NODE_EMPTY)
		make_jump(ir, IR_JMP, NO_REG, l_cond);

	make_label(ir, l_body);
	gen_scoped_body(ir, body);
	if (ir->loops[slot].cont_label != NO_LABEL)
		make_label(ir, ir->loops[slot].cont_label);
	gen_stmt(ir, updt);
	make_label(ir, l_cond);
	if (cond->type == NODE_EMPTY) make_jump(ir, IR_JMP, NO_REG, l_body);
	else gen_jump_if(ir, cond, l_body, 1);

	uint32_t brk = ir->loops[slot].break_label;

	ir->loop_count--;
	if (els != NO_NODE) gen_scoped_body(ir, nodes + nodes[els].child);
	if (brk != NO_LABEL) make_label(ir, brk);
	if (ir->dwarf) dw_scope_end(ir, saved);
}

static uint32_t ir_case_body (IR *ir, uint32_t clause)
{
	uint32_t v = ir->ast->nodes[clause].child;
	while (v != NO_NODE && ir->ast->nodes[v].type != NODE_BLOCK)
		v = ir->ast->nodes[v].next_bro;
	return v;
}

static void gen_switch_tests(IR *ir, uint32_t cond, uint32_t scrut, TypeId type, uint32_t *labels, uint32_t dflt)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t clause = nodes[cond].next_bro;
	uint32_t k = 0;

	while (clause != NO_NODE) {
		ASTNode *c = nodes + clause;

		if (c->type != NODE_DEFAULT) {
			uint32_t v = c->child;

			while (v != NO_NODE && nodes[v].type != NODE_BLOCK) {
				uint32_t eq = make_op(ir, IR_EQ, scrut,
						gen_expr(ir, nodes + v), type);

				make_jump(ir, IR_JNZ, eq, labels[k]);
				v = nodes[v].next_bro;
			}
		}
		k++;
		clause = nodes[clause].next_bro;
	}
	make_jump(ir, IR_JMP, NO_REG, dflt);
}

#define SWITCH_TBL_MIN 6
#define SWITCH_TBL_SPAN 3
#define SWITCH_TBL_MAX 512
#define SWITCH_TREE_MIN 8

typedef struct {
	uint64_t bits;
	uint32_t label;
} SwitchCase;

static uint64_t switch_case_bits (IR *ir, uint32_t idx, TypeId type)
{
	ASTNode *nodes = ir->ast->nodes;
	uint64_t bits;
	uint32_t size = types[type].size;

	while (nodes[idx].type == NODE_CAST) idx = nodes[idx].child;
	if (nodes[idx].type == NODE_LIT_CHAR) bits = (uint64_t)(int64_t)nodes[idx].chr;
	else bits = nodes[idx].u64;

	if (size < 8) {
		uint64_t mask = (1ull << (size * 8)) - 1;

		bits &= mask;
		if (types[type].sign && (bits & (1ull << (size * 8 - 1)))) bits |= ~mask;
	}
	return bits;
}

static int switch_compare (uint64_t a, uint64_t b, int sgn)
{
	if (sgn) return (int64_t)a < (int64_t)b ? -1 : (int64_t)a > (int64_t)b;
	return a < b ? -1 : a > b;
}

static int switch_range (SwitchCase *cases, uint32_t n, TypeId type, uint64_t *lo, uint64_t *hi)
{
	int sgn = types[type].sign;
	uint64_t span;

	*lo = cases[0].bits;
	*hi = cases[0].bits;
	for (uint32_t k = 1; k < n; k++) {
		if (switch_compare(cases[k].bits, *lo, sgn) < 0) *lo = cases[k].bits;
		if (switch_compare(cases[k].bits, *hi, sgn) > 0) *hi = cases[k].bits;
	}
	span = *hi - *lo;
	return span < SWITCH_TBL_MAX && span + 1 <= (uint64_t)n * SWITCH_TBL_SPAN;
}

static void gen_switch_table(IR *ir, uint32_t scrut, TypeId type, SwitchCase *cases, uint32_t n, uint64_t lo, uint64_t hi, uint32_t dflt)
{
	uint32_t span = (uint32_t)(hi - lo + 1);
	uint32_t *table = arena_alloc(ir->arena, sizeof(uint32_t) * span);
	uint32_t wide = scrut;

	for (uint32_t k = 0; k < span; k++) table[k] = dflt;
	for (uint32_t k = 0; k < n; k++) table[(uint32_t)(cases[k].bits - lo)] = cases[k].label;
	if (types[type].size < 8) wide = make_op(ir, IR_EXTEND, scrut, NO_REG, TYPE_u64);

	uint32_t base = make_const(ir, (int64_t)lo, TYPE_u64);
	uint32_t idx = make_op(ir, IR_SUB, wide, base, TYPE_u64);
	uint32_t limit = make_const(ir, (int64_t)span, TYPE_u64);
	uint32_t ge = make_op(ir, IR_GE, idx, limit, TYPE_u64);

	make_jump(ir, IR_JNZ, ge, dflt);
	make_jump_table(ir, idx, table, span);
}

typedef struct {
	IR *ir;
	SwitchCase *cases;
	uint32_t idx;
	uint32_t dflt;
	uint64_t base;
} SwitchTree;

static void sort_cases (SwitchCase *cases, uint32_t n, int sgn)
{
	for (uint32_t i = 1; i < n; i++) {
		SwitchCase cur = cases[i];
		uint32_t j = i;

		while (j && switch_compare(cases[j - 1].bits, cur.bits, sgn) > 0) {
			cases[j] = cases[j - 1];
			j--;
		}
		cases[j] = cur;
	}
}

static void gen_switch_tree (SwitchTree *t, int lo, int hi)
{
	IR *ir = t->ir;
	int mid = lo + (hi - lo) / 2;

	if (lo >= hi) {
		make_jump(ir, IR_JMP, NO_REG, t->dflt);
		return;
	}
	uint32_t right = ir->label_count++;
	uint32_t pivot_const = make_const(ir, (int64_t)(t->cases[mid].bits - t->base), TYPE_u64);
	uint32_t test = make_op(ir, IR_GT, t->idx, pivot_const, TYPE_u64);

	make_jump(ir, IR_JNZ, test, right);
	test = make_op(ir, IR_EQ, t->idx, pivot_const, TYPE_u64);
	make_jump(ir, IR_JNZ, test, t->cases[mid].label);
	gen_switch_tree(t, lo, mid);
	make_label(ir, right);
	gen_switch_tree(t, mid + 1, hi);
}

static void gen_switch_sparse(IR *ir, uint32_t scrut, TypeId type, SwitchCase *cases, uint32_t n, uint32_t dflt)
{
	SwitchTree t = { .ir = ir, .cases = cases, .dflt = dflt };
	uint32_t wide = scrut;

	sort_cases(cases, n, types[type].sign);
	t.base = cases[0].bits;
	if (types[type].size < 8) wide = make_op(ir, IR_EXTEND, scrut, NO_REG, TYPE_u64);
	t.idx = make_op(ir, IR_SUB, wide,
			make_const(ir, (int64_t)t.base, TYPE_u64), TYPE_u64);
	gen_switch_tree(&t, 0, (int)n);
}

typedef struct {
	SwitchCase *cases;
	uint32_t *labels;
	uint32_t filled;
	uint32_t dflt;
} SwitchInfo;

static uint32_t switch_count_values (IR *ir, uint32_t cond)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t ncase = 0;

	for (uint32_t clause = nodes[cond].next_bro; clause != NO_NODE;
			clause = nodes[clause].next_bro) {
		if (nodes[clause].type == NODE_DEFAULT) continue;
		for (uint32_t v = nodes[clause].child; v != NO_NODE
				&& nodes[v].type != NODE_BLOCK; v = nodes[v].next_bro) ncase++;
	}
	return ncase;
}

static void switch_collect (IR *ir, uint32_t cond, TypeId type, SwitchInfo *si)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t k = 0;

	for (uint32_t clause = nodes[cond].next_bro; clause != NO_NODE;
			clause = nodes[clause].next_bro, k++) {
		si->labels[k] = ir->label_count++;
		if (nodes[clause].type == NODE_DEFAULT) {
			si->dflt = si->labels[k];
			continue;
		}
		for (uint32_t v = nodes[clause].child; v != NO_NODE
				&& nodes[v].type != NODE_BLOCK; v = nodes[v].next_bro) {
			si->cases[si->filled].bits = switch_case_bits(ir, v, type);
			si->cases[si->filled++].label = si->labels[k];
		}
	}
}

static void gen_switch (IR *ir, ASTNode *n)
{
	ASTNode *nodes = ir->ast->nodes;
	uint32_t cond = n->child;
	TypeId type = nodes[cond].data_type;
	uint32_t scrut = gen_expr(ir, nodes + cond);
	uint32_t end = ir->label_count++;
	uint32_t ncase = switch_count_values(ir, cond);
	SwitchInfo si = { 0 };
	uint64_t lo;
	uint64_t hi;
	uint32_t k = 0;

	si.labels = arena_alloc(ir->arena, sizeof(uint32_t) * (ncase + 2));
	si.cases = arena_alloc(ir->arena, sizeof(SwitchCase) * (ncase + 1));
	switch_collect(ir, cond, type, &si);
	if (si.filled >= SWITCH_TBL_MIN
			&& switch_range(si.cases, si.filled, type, &lo, &hi))
		gen_switch_table(ir, scrut, type, si.cases, si.filled, lo, hi, si.dflt);
	else if (si.filled >= SWITCH_TREE_MIN)
		gen_switch_sparse(ir, scrut, type, si.cases, si.filled, si.dflt);
	else gen_switch_tests(ir, cond, scrut, type, si.labels, si.dflt);

	for (uint32_t clause = nodes[cond].next_bro; clause != NO_NODE;
			clause = nodes[clause].next_bro, k++) {
		make_label(ir, si.labels[k]);
		gen_stmt(ir, nodes + ir_case_body(ir, clause));
		make_jump(ir, IR_JMP, NO_REG, end);
	}
	make_label(ir, end);
}

static uint32_t typed_class_ptr (IR *ir, uint32_t node)
{
	TypeId ptr = type_ptr_repr(ir->ast->nodes[node].data_type);

	if (ptr == TYPE_ERROR) return TYPE_ERROR;
	return type_canon(type_unconst_of(types[ptr].base));
}

static uint32_t adjust_destroy_ptr (IR *ir, uint32_t ptr, TypeId cls, uint32_t sym)
{
	uint32_t off;

	if (sym == NO_SYMBOL || cls == TYPE_ERROR) return ptr;
	Symbol *fn = ir->symtab->symbols + sym;

	if (!type_class_offset(cls, fn->owner, &off) || !off) return ptr;
	return make_op(ir, IR_ADD, ptr, make_const(ir, off, TYPE_i64), TYPE_i64);
}

static void gen_drop (IR *ir, ASTNode *n)
{
	uint32_t from = ir->instr_count;
	uint32_t ptr = gen_expr(ir, ir->ast->nodes + n->child);
	TypeId cls = typed_class_ptr(ir, n->child);

	for (uint32_t i = from; i < ir->instr_count; i++)
		ir->origins[i] = IR_ORIGIN_LIFECYCLE_TARGET;
	if (ir_make_dyn_destroy(ir, ptr, cls, IR_ORIGIN_DYN_DESTROY)) return;
	if (n->sym == NO_SYMBOL) return;
	ptr = adjust_destroy_ptr(ir, ptr, cls, n->sym);
	make_arg(ir, ptr, 0);
	make_call(ir, ir->symtab->symbols[n->sym].ir_id, 1, TYPE_VOID);
}

static void tag_reset_init_call (IR *ir, uint32_t from, uint32_t init_sym)
{
	uint32_t init_id = ir->symtab->symbols[init_sym].ir_id;
	uint32_t at = NO_REG;

	for (uint32_t i = from; i < ir->instr_count; i++)
		if (ir->instrs[i].op == IR_CALL && ir->instrs[i].target == init_id)
			at = i;
	if (at != NO_REG) ir->origins[at] = IR_ORIGIN_RESET_INIT;
}

static void gen_reset (IR *ir, ASTNode *n)
{
	ASTNode *target = ir->ast->nodes + n->child;
	uint32_t args = target->next_bro;
	uint32_t from = ir->instr_count;
	uint32_t ptr = gen_expr(ir, target);
	TypeId cls = typed_class_ptr(ir, n->child);

	for (uint32_t i = from; i < ir->instr_count; i++)
		ir->origins[i] = IR_ORIGIN_LIFECYCLE_TARGET;
	if (!ir_make_dyn_destroy(ir, ptr, cls, IR_ORIGIN_RESET_DESTROY)
			&& n->sym != NO_SYMBOL) {
		uint32_t dptr = adjust_destroy_ptr(ir, ptr, cls, n->sym);

		make_arg(ir, dptr, 0);
		make_call(ir, ir->symtab->symbols[n->sym].ir_id, 1, TYPE_VOID);
		ir->origins[ir->instr_count - 1] = IR_ORIGIN_RESET_DESTROY;
	}
	if ((uint32_t)n->u64 != NO_SYMBOL) {
		ASTNode call = *n;
		uint32_t from = ir->instr_count;

		call.child = args;
		call.sym = (uint32_t)n->u64;
		call.data_type = cls;
		gen_ctor_call(ir, &call, ptr);
		tag_reset_init_call(ir, from, (uint32_t)n->u64);
	}
}

static void gen_stmt_inner (IR *ir, ASTNode *n)
{
	switch (n->type)
	{
	case NODE_VAR_DEC: gen_var_dec(ir, n); return;
	case NODE_ARR_DEC: gen_var_dec(ir, n); return;
	case NODE_BLOCK: gen_block(ir, n); return;
	case NODE_RET: gen_return(ir, n); return;
	case NODE_WHILE: gen_while(ir, n); return;
	case NODE_DO_WHILE: gen_do_while(ir, n); return;
	case NODE_FOR: gen_for(ir, n); return;
	case NODE_BREAK: case NODE_CONTINUE: gen_loop_jump(ir, n); return;
	case NODE_IF: gen_if(ir, n); return;
	case NODE_SWITCH: gen_switch(ir, n); return;
	case NODE_INC: case NODE_DEC: gen_inc_dec(ir, n); return;
	case NODE_DELETE: gen_delete(ir, n); return;
	case NODE_DROP: gen_drop(ir, n); return;
	case NODE_RESET: gen_reset(ir, n); return;
	case NODE_DEFER: defer_register(ir, n); return;
	case NODE_MULTI_ASSIGN: gen_multi_assign(ir, n); return;
	case NODE_EMPTY: return;
	default: gen_expr(ir, n); return;
	}
}

static void gen_stmt (IR *ir, ASTNode *n)
{
	uint16_t prev = ir->cur_line;
	uint16_t prev_col = ir->cur_col;

	ir->cur_line = n->line;
	ir->cur_col = n->col;
	gen_stmt_inner(ir, n);
	ir->cur_line = prev;
	ir->cur_col = prev_col;
	for (uint32_t i = 0; i < ir->temp_count; i++)
		ir->temps[i].busy = 0;
}

static void gen_block_body (IR *ir, ASTNode *parent)
{
	uint32_t stmt = parent->child;
	while (stmt != NO_NODE) {
		ASTNode *n = ir->ast->nodes + stmt;
		gen_stmt(ir, n);
		stmt = n->next_bro;
	}
}

static uint32_t dw_scope_begin (IR *ir)
{
	uint32_t saved = ir->cur_scope;
	uint32_t fn = ir->debug.scopes[saved].fn;
	uint32_t start = ir->instr_count - ir->fns[fn].start;

	ir->cur_scope = debug_open_scope(ir, start);
	return saved;
}

static void dw_scope_end (IR *ir, uint32_t saved)
{
	uint32_t fn = ir->debug.scopes[saved].fn;

	debug_close_scope(ir, ir->instr_count - ir->fns[fn].start);
	ir->cur_scope = saved;
}

static void gen_block (IR *ir, ASTNode *parent)
{
	uint32_t saved = NO_REG;
	uint32_t mark = ir->defer_depth;

	if (!ir->dwarf) {
		gen_block_body(ir, parent);
		for (uint32_t d = ir->defer_depth; d > mark; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
		ir->defer_depth = mark;
		return;
	}
	saved = dw_scope_begin(ir);
	gen_block_body(ir, parent);
	for (uint32_t d = ir->defer_depth; d > mark; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
	ir->defer_depth = mark;
	dw_scope_end(ir, saved);
}

static uint32_t dec_aggregate_param (IR *ir, Symbol *s, uint32_t idx)
{
	TypeId ptr = type_ptr_to(type_flat_element(s->type));
	int dyn = type_dyn_rank(s->type);

	s->ir_id = new_reg(ir, ptr);
	s->ir_dims = arena_alloc(ir->arena, (size_t)dyn * sizeof(uint32_t));
	make_arg_dec(ir, s->ir_id, idx++, ptr);
	for (int d = 0; d < dyn; d++) {
		s->ir_dims[d] = new_reg(ir, TYPE_i64);
		make_arg_dec(ir, s->ir_dims[d], idx++, TYPE_i64);
	}
	return idx;
}

static uint32_t dec_struct_regs (IR *ir, Symbol *s, uint32_t idx)
{
	uint32_t n8 = struct_eightbytes(s->type);

	s->ir_id = new_reg(ir, TYPE_u64);
	make_arg_dec(ir, s->ir_id, idx++, TYPE_u64);
	if (n8 == 2) make_arg_dec(ir, new_reg(ir, TYPE_u64), idx++, TYPE_u64);
	return idx;
}

static void spill_struct_params (IR *ir, uint32_t node)
{
	uint32_t p = ir->ast->nodes[node].child;

	for (; p != NO_NODE; p = ir->ast->nodes[p].next_bro) {
		Symbol *s = ir->symtab->symbols + ir->ast->nodes[p].sym;
		uint32_t words[2] = { s->ir_id, s->ir_id + 1 };
		uint32_t obj;

		if (!struct_eightbytes(s->type)) continue;
		if (struct_eightbytes(s->type) == 1) words[1] = NO_REG;
		s->ir_id = new_reg(ir, s->type);
		obj = local_storage_addr(ir, s, s->type);
		unpack_struct(ir, obj, s->type, words);
		s->ir_id = obj;
	}
}

static void gen_args_dec (IR *ir, uint32_t node)
{
	uint32_t p = ir->ast->nodes[node].child;
	uint32_t idx = ir->sret == NO_REG ? 0 : 1;

	while (p != NO_NODE) {
		ASTNode *n = ir->ast->nodes + p;
		Symbol *s = ir->symtab->symbols + n->sym;
		TypeKind kind = type_kind(s->type);

		if (struct_eightbytes(s->type)) {
			idx = dec_struct_regs(ir, s, idx);
		} else if (kind == TK_ARRAY || kind == TK_SLICE || (kind == TK_STRUCT || kind == TK_CLASS)) {
			idx = dec_aggregate_param(ir, s, idx);
		} else {
			s->ir_id = new_reg(ir, s->type);
			if (s->addressed) ir->addressed[s->ir_id] = 1;
			make_arg_dec(ir, s->ir_id, idx++, s->type);
		}
		p = n->next_bro;
	}
	spill_struct_params(ir, node);
}

static void fn_end (IR *ir, uint32_t idx)
{
	IRFn *fn = ir->fns + idx;

	make_ret(ir, NO_REG, TYPE_VOID);
	fn->count = ir->instr_count - fn->start;
	fn->reg_count = ir->reg_count;
	fn->reg_cap = ir->reg_type_cap;
	fn->addressed_cap = ir->addressed_cap;
	fn->reg_types = ir->reg_types;
	fn->addressed = ir->addressed;
	fn->sret = ir->sret;
	fn->no_tail = ir->no_tail;
}

static int nrvo_scan (IR *ir, uint32_t idx, uint32_t *sym)
{
	ASTNode *n = ir->ast->nodes + idx;

	if (n->type == NODE_RET) {
		ASTNode *val = n->child == NO_NODE ? NULL : ir->ast->nodes + n->child;
		if (!val || val->type != NODE_ID || val->next_bro != NO_NODE) return 0;
		if (*sym != NO_SYMBOL && *sym != val->sym) return 0;
		*sym = val->sym;
		return 1;
	}
	for (uint32_t k = n->child; k != NO_NODE; k = ir->ast->nodes[k].next_bro) {
		if (!nrvo_scan(ir, k, sym)) return 0;
	}
	return 1;
}

static uint32_t find_nrvo (IR *ir, uint32_t ret, uint32_t body)
{
	TypeId type = ir->ast->nodes[ret].data_type;

	if (ir->sret == NO_REG || !type_is_struct_like(type)) return NO_SYMBOL;
	if (ir->ast->nodes[ret].child != NO_NODE || struct_is_small(type)) return NO_SYMBOL;

	uint32_t sym = NO_SYMBOL;
	if (!nrvo_scan(ir, body, &sym) || sym == NO_SYMBOL) return NO_SYMBOL;

	Symbol *s = ir->symtab->symbols + sym;
	if (s->kind != SYMBOL_VAR || !s->depth || s->is_static) return NO_SYMBOL;
	return s->type == type ? sym : NO_SYMBOL;
}

static void reset_fn_state (IR *ir, uint32_t fn_idx, uint32_t ret_node)
{
	ir->reg_count = 0;
	ir->reg_types = NULL;
	ir->reg_type_cap = 0;
	ir->addressed = NULL;
	ir->addressed_cap = 0;
	ir->no_tail = 0;
	ir->temp_count = 0;
	ir->loop_count = 0;
	ir->defer_depth = 0;
	ir->cur_fn = fn_idx;
	ir->sret = NO_REG;
	ir->ret_node = ret_node;
	ir->desc_epoch++;
	ir->fns[fn_idx].start = ir->instr_count;
}

static void gen_vptr_prologue (IR *ir, ASTNode *n)
{
	if (!(n->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY))) return;
	if (n->sym == NO_SYMBOL) return;
	Symbol *fs = ir->symtab->symbols + n->sym;
	TypeId owner = fs->owner;

	if (owner >= type_count || type_kind(owner) != TK_CLASS
			|| !types[owner].has_vtable) return;
	uint32_t first = ir->ast->nodes[n->child].child;

	if (first == NO_NODE || !(ir->ast->nodes[first].flags & NODE_FLAG_SELF))
		return;
	Symbol *sp = ir->symtab->symbols + ir->ast->nodes[first].sym;

	ir_store_vptr(ir, sp->ir_id, owner);
}

static void gen_fn (IR *ir, ASTNode *n, uint32_t fn_idx)
{
	uint32_t args = n->child;
	uint32_t ret = ir->ast->nodes[args].next_bro;
	uint32_t body = ir->ast->nodes[ret].next_bro;

	reset_fn_state(ir, fn_idx, ret);
	ir->fns[fn_idx].line = n->line;
	ir->cur_line = n->line;
	ir->cur_col = n->col;
	if (fn_uses_sret(ir, ret)) {
		TypeId ptr = type_ptr_to(ret_buf_type(ir, ret));

		ir->sret = new_reg(ir, ptr);
		make_arg_dec(ir, ir->sret, 0, ptr);
	}
	gen_args_dec(ir, args);
	gen_vptr_prologue(ir, n);
	ir->nrvo = find_nrvo(ir, ret, body);
	if (ir->dwarf) ir->cur_scope = debug_open_fn(ir, fn_idx);
	gen_block_body(ir, ir->ast->nodes + body);
	for (uint32_t d = ir->defer_depth; d > 0; d--) defer_anchor(ir, ir->defer_stack[d - 1]);
	gen_base_destroy(ir);
	if (ir->dwarf) {
		debug_close_scope(ir, ir->instr_count - ir->fns[fn_idx].start);
		ir->cur_scope = NO_REG;
	}
	fn_end(ir, fn_idx);
}

static int bind_image (IR *ir, ASTNode *n, Symbol *s)
{
	if (ir->init_dirty) return 0;
	IRGlobal *g = ir->globals + s->ir_id;
	TypeKind kind = type_kind(s->type);

	if ((kind != TK_STRUCT && kind != TK_CLASS) && kind != TK_ARRAY) return 0;
	if (type_dyn_rank(s->type) > 0) return 0;
	uint8_t *img = const_image(ir, n->child, s->type);
	if (!img) return 0;
	g->image = img;
	g->init_kind = IR_INIT_IMAGE;
	g->has_init = 1;
	return 1;
}

static void gen_var_init (IR *ir, uint32_t idx)
{
	ASTNode *n = ir->ast->nodes + idx;
	Symbol *s = ir->symtab->symbols + n->sym;

	if (ir->dwarf) {
		ir->cur_line = n->line;
		ir->cur_col = n->col;
	}
	if (n->child == NO_NODE) return;
	if (bind_image(ir, n, s)) return;
	if (type_dyn_rank(s->type) > 0 || type_kind(s->type) == TK_SLICE
			|| type_kind(s->type) == TK_ARRAY || type_is_struct_like(s->type)) {
		uint32_t base = new_reg(ir, TYPE_i64);

		make_addr_global(ir, base, s->ir_id, s->type);
		if (type_dyn_rank(s->type) > 0 || type_kind(s->type) == TK_SLICE)
			gen_slice_desc(ir, base, ir->ast->nodes + n->child, s->type);
		else if (type_is_struct_like(s->type))
			gen_struct_into(ir, base, n->child, s->type, 1);
		else gen_array_init(ir, base, n->child, s->type, 0);
		return;
	}
	uint32_t val = gen_expr(ir, ir->ast->nodes + n->child);

	make_str_global(ir, s->ir_id, val, s->type);
}

static void gen_init_fn (IR *ir)
{
	reset_fn_state(ir, ir->init_fn, NO_NODE);
	for (uint32_t i = 0; i < ir->init_dep_count; i++) {
		Symbol *sym = ir->symtab->symbols + ir->init_deps[i];

		make_call(ir, sym->ir_id, 0, TYPE_VOID);
	}
	for (uint32_t i = 0; i < ir->static_count; i++)
		gen_var_init(ir, ir->statics[i]);
	for (uint32_t i = 0; i < ir->init_order_count; i++) {
		ASTNode *n = ir->ast->nodes + ir->init_order[i];
		uint32_t from = ir->instr_count;

		if (ir->symtab->symbols[n->sym].is_static) continue;
		gen_var_init(ir, ir->init_order[i]);
		for (uint32_t i = from; i < ir->instr_count && !ir->init_dirty; i++)
			ir->init_dirty = ir->instrs[i].op == IR_CALL;
	}
	fn_end(ir, ir->init_fn);
}

static void gen_class_fns (IR *ir, ASTNode *cls)
{
	for (uint32_t m = cls->child; m != NO_NODE; m = ir->ast->nodes[m].next_bro) {
		ASTNode *fn = ir->ast->nodes + m;

		if (fn->type == NODE_FN_DEC && fn->tmpl == NO_TMPL
				&& !(fn->flags & NODE_FLAG_IMPORTED))
			gen_fn(ir, fn, ir->symtab->symbols[fn->sym].ir_id);
	}
}

static void gen_fns (IR *ir)
{
	uint32_t idx = ir->ast->nodes[0].child;
	while (idx != NO_NODE) {
		ASTNode *n = ir->ast->nodes + idx;
		if (n->type == NODE_FN_DEC && n->tmpl == NO_TMPL
				&& !(n->flags & NODE_FLAG_IMPORTED))
			gen_fn(ir, n, ir->symtab->symbols[n->sym].ir_id);
		else if (n->type == NODE_CLASS_DEC)
			gen_class_fns(ir, n);
		idx = n->next_bro;
	}
}

static uint32_t collect_top_defers (IR *ir, uint32_t **out)
{
	uint32_t count = 0;
	uint32_t idx = ir->ast->nodes[0].child;

	while (idx != NO_NODE) {
		if (ir->ast->nodes[idx].type == NODE_DEFER) count++;
		idx = ir->ast->nodes[idx].next_bro;
	}
	if (!count) return 0;
	uint32_t *nodes = arena_alloc(ir->arena, sizeof(uint32_t) * count);
	uint32_t n = 0;

	idx = ir->ast->nodes[0].child;
	while (idx != NO_NODE) {
		if (ir->ast->nodes[idx].type == NODE_DEFER) nodes[n++] = idx;
		idx = ir->ast->nodes[idx].next_bro;
	}
	*out = nodes;
	return count;
}

static int has_module_globals (IR *ir)
{
	for (uint32_t i = 0; i < ir->global_count; i++)
		if (!ir->globals[i].is_extern
				&& ir->globals[i].init_kind != IR_INIT_TABLE) return 1;
	return 0;
}

static char *dup_suffix (IR *ir, const char *base, const char *suffix)
{
	size_t blen = strlen(base);
	size_t slen = strlen(suffix);
	char *p = arena_alloc(ir->arena, blen + slen + 1);

	memcpy(p, base, blen);
	memcpy(p + blen, suffix, slen + 1);
	return p;
}

static void gen_destroy_all (IR *ir, uint32_t destroy_idx)
{
	const char *dsym = ir->fns[destroy_idx].sym;
	IRFn fn = {0};

	fn.sym = dup_suffix(ir, dsym, "_all");
	fn.name = fn.sym;
	fn.len = (uint16_t)strlen(fn.sym);
	fn.ret_type = TYPE_VOID;
	fn.is_pub = 1;
	fn.is_destroy = 1;
	fn.no_tail = 1;
	uint32_t fidx = push_fn(ir, &fn);

	reset_fn_state(ir, fidx, NO_NODE);
	make_call(ir, destroy_idx, 0, TYPE_VOID);
	for (uint32_t i = 0; i < ir->destroy_dep_count; i++)
		make_call(ir, ir->symtab->symbols[ir->destroy_deps[i]].ir_id, 0, TYPE_VOID);
	fn_end(ir, fidx);
	ir->destroy_all_fn = fidx;
}

uint32_t gen_destroy_fn (IR *ir)
{
	uint32_t *nodes;
	uint32_t count = collect_top_defers(ir, &nodes);

	if (!count && !ir->destroy_dep_count && !has_module_globals(ir)) return NO_REG;
	IRFn fn = {0};

	fn.sym = mangle_destroy(ir->arena, ir->mod);
	fn.name = fn.sym;
	fn.len = (uint16_t)strlen(fn.sym);
	fn.ret_type = TYPE_VOID;
	fn.is_pub = 1;
	fn.is_destroy = 1;
	fn.no_tail = 1;
	uint32_t fidx = push_fn(ir, &fn);

	reset_fn_state(ir, fidx, NO_NODE);
	uint32_t gid = ir_declare_scratch_global(ir, dup_suffix(ir, fn.sym, "_done"));
	uint32_t seen = make_ld_global(ir, gid, TYPE_i64);
	uint32_t skip = ir->label_count++;

	ir->destroy_done_global = gid;
	make_jump(ir, IR_JNZ, seen, skip);
	make_str_global(ir, gid, make_const(ir, 1, TYPE_i64), TYPE_i64);
	for (uint32_t i = count; i > 0; i--)
		gen_stmt(ir, ir->ast->nodes + (uint32_t)ir->ast->nodes[nodes[i - 1]].u64);
	ir->destroy_globs_point = ir->instr_count - ir->fns[fidx].start;
	make_label(ir, skip);
	fn_end(ir, fidx);
	if (count && ir->fns[fidx].count <= 1) {
		ir->fn_count--;
		return NO_REG;
	}
	ir->destroy_fn = fidx;
	gen_destroy_all(ir, fidx);
	return fidx;
}

void ir_gen (IR *ir)
{
	IRFn init_fn = {
		.name = INIT_FN_NAME,
		.sym = mangle_init(ir->arena, ir->mod),
		.len = sizeof(INIT_FN_NAME) - 1,
		.ret_type = TYPE_VOID,
		.is_pub = 1
	};

	ir->init_fn = push_fn(ir, &init_fn);
	ir_scan_structs(ir);
	declare_globals(ir);
	ir_declare_vtables(ir);
	ir_resolve_allocator(ir);
	gen_init_fn(ir);
	gen_fns(ir);
	gen_destroy_fn(ir);
}
