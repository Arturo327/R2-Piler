#include "destroy/destroy.h"
#include "destroy/buf.h"
#include "ir/internal.h"

static IRInstr blank (uint8_t op)
{
	IRInstr i = { .dst = NO_REG, .src1 = NO_REG, .src2 = NO_REG };

	i.op = op;
	return i;
}

static void make_arg_ins (IR *ir, IRBuf *b, uint32_t val, uint32_t slot)
{
	IRInstr i = blank(IR_ARG);

	i.src1 = val;
	i.target = slot;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void make_call_ins (IR *ir, IRBuf *b, uint32_t fn, uint32_t argc)
{
	IRInstr i = blank(IR_CALL);

	i.target = fn;
	i.argc = (uint16_t)argc;
	i.data_type = TYPE_VOID;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void make_addr_ins (IR *ir, IRBuf *b, uint32_t dst, uint32_t root, TypeId type)
{
	IRInstr i = blank(IR_ADDR_LOCAL);

	i.dst = dst;
	i.src1 = root;
	i.data_type = type;
	ir->addressed[root] = 1;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void make_destroy (Destroyer *d, IRBuf *b, uint32_t sym, uint32_t ptr)
{
	IR *ir = d->ir;
	uint32_t argc = 0;

	if (sym == NO_SYMBOL) return;
	if (destroy_has_self(ir, sym)) {
		make_arg_ins(ir, b, ptr, 0);
		argc = 1;
	}
	make_call_ins(ir, b, ir->symtab->symbols[sym].ir_id, argc);
}

static uint32_t make_cell_load (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	TypeId root_t = ir->reg_types[ins->reg];
	TypeId ptr_t = type_ptr_to(types[root_t].base);
	uint32_t addr = new_reg(ir, TYPE_i64);
	uint32_t val = new_reg(ir, ptr_t);
	IRInstr i = blank(IR_LD_PTR);

	make_addr_ins(ir, b, addr, ins->reg, root_t);
	i.dst = val;
	i.src1 = addr;
	i.imm64 = ins->off;
	i.data_type = ptr_t;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return val;
}

static void make_ident (Destroyer *d, IRBuf *b, Insertion *ins)
{
	Ident *id = d->idents + ins->ident;
	IR *ir = d->ir;

	if (id->kind == IDENT_STACK) {
		uint32_t addr = new_reg(ir, TYPE_i64);

		make_addr_ins(ir, b, addr, ins->reg, ir->reg_types[ins->reg]);
		make_destroy(d, b, id->destroy_sym, addr);
		return;
	}
	uint32_t ptr = ins->cell ? make_cell_load(d, b, ins) : ins->reg;
	if (ident_destroy(id)) make_destroy(d, b, id->destroy_sym, ptr);
	if (ident_free(id)) {
		make_arg_ins(ir, b, ptr, 0);
		make_call_ins(ir, b, d->free_fn, 1);
	}
}

static void make_global_ins (IR *ir, IRBuf *b, uint8_t op, uint32_t dst, uint32_t g, TypeId type)
{
	IRInstr i = blank(op);

	i.dst = dst;
	i.target = g;
	i.data_type = type;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void make_global_ident (Destroyer *d, IRBuf *b, Insertion *ins)
{
	Ident *id = d->idents + ins->ident;
	IR *ir = d->ir;
	IRGlobal *g = ir->globals + ins->reg;
	TypeId t = g->type;

	if (type_kind(t) == TK_CLASS) {
		uint32_t addr = new_reg(ir, TYPE_i64);

		make_global_ins(ir, b, IR_ADDR_GLOBAL, addr, ins->reg, t);
		make_destroy(d, b, id->destroy_sym, addr);
		return;
	}
	uint32_t val = new_reg(ir, t);

	make_global_ins(ir, b, IR_LD_GLOBAL, val, ins->reg, t);
	if (ident_destroy(id)) make_destroy(d, b, id->destroy_sym, val);
	if (!ident_free(id)) return;
	make_arg_ins(ir, b, val, 0);
	make_call_ins(ir, b, d->free_fn, 1);
}

static int needs_free_fn (Destroyer *d)
{
	for (uint32_t i = 0; i < d->insert_count; i++)
		if (ident_free(d->idents + d->inserts[i].ident)) return 1;
	return 0;
}

static void make_point (Destroyer *d, IRBuf *b, uint32_t f, uint32_t k, uint32_t *pos, int *touched, int before)
{
	while (*pos < d->insert_count && d->inserts[*pos].fn == f
			&& d->inserts[*pos].point == k && d->inserts[*pos].before == before) {
		Ident *p = d->idents + d->inserts[*pos].ident;

		if (d->inserts[*pos].global) {
			make_global_ident(d, b, d->inserts + *pos);
			*touched = 1;
		} else if (ident_free(p) || ident_destroy(p)) {
			make_ident(d, b, d->inserts + *pos);
			*touched = 1;
		}
		(*pos)++;
	}
}

static void rebuild_fn (Destroyer *d, IRBuf *b, uint32_t f, uint32_t *pos)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + f;
	uint32_t start = fn->start;
	uint32_t count = fn->count;
	int touched = 0;

	ir->reg_types = fn->reg_types;
	ir->reg_type_cap = fn->reg_cap;
	ir->addressed = fn->addressed;
	ir->addressed_cap = fn->addressed_cap;
	ir->reg_count = fn->reg_count;
	fn->start = b->count;
	for (uint32_t k = 0; k < count; k++) {
		make_point(d, b, f, k, pos, &touched, 1);
		buf_push(ir, b, ir->instrs + start + k, ir->origins[start + k], ir->origin_ids[start + k]);
		make_point(d, b, f, k, pos, &touched, 0);
	}
	fn->count = b->count - fn->start;
	fn->reg_count = ir->reg_count;
	fn->reg_cap = ir->reg_type_cap;
	fn->reg_types = ir->reg_types;
	fn->addressed = ir->addressed;
	fn->addressed_cap = ir->addressed_cap;
	if (touched) fn->no_tail = 1;
}

void insert_destroyers (Destroyer *d)
{
	IR *ir = d->ir;

	if (!d->insert_count) return;
	d->free_fn = needs_free_fn(d) ? ir_libc_fn(ir, 1) : NO_REG;
	uint32_t pos = 0;
	IRBuf b;

	buf_init(ir, &b, ir->instr_count + d->insert_count * 4 + 16);
	for (uint32_t f = 0; f < ir->fn_count; f++) rebuild_fn(d, &b, f, &pos);
	ir->instrs = b.instrs;
	ir->origins = b.origins;
	ir->origin_ids = b.ids;
	ir->instr_count = b.count;
	ir->instr_cap = b.cap;
	ir->reg_types = NULL;
	ir->reg_type_cap = 0;
	ir->addressed = NULL;
	ir->addressed_cap = 0;
	ir->reg_count = 0;
}