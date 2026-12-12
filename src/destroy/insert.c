#include "destroy/destroy.h"
#include "destroy/buf.h"
#include "ir/internal.h"

#include <string.h>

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
	Ident *id = d->idents + ins->ident;
	TypeId root_t = ir->reg_types[ins->reg];
	TypeId ptr_t = id->cell_type ? id->cell_type : type_ptr_to(types[root_t].base);
	uint32_t addr = new_reg(ir, TYPE_i64);
	uint32_t val = new_reg(ir, ptr_t);
	IRInstr i = blank(IR_LD_PTR);

	if (ins->space == 1) {
		i.dst = val;
		i.src1 = ins->reg;
		i.imm64 = ins->off;
		i.data_type = ptr_t;
		buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
		return val;
	}
	make_addr_ins(ir, b, addr, ins->reg, root_t);
	i.dst = val;
	i.src1 = addr;
	i.imm64 = ins->off;
	i.data_type = ptr_t;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return val;
}

static uint32_t find_release (IR *ir, const char *sym)
{
	if (!sym || strcmp(sym, "free") == 0) return ir_libc_fn(ir, 1);
	for (uint32_t i = 0; i < ir->fn_count; i++)
		if (strcmp(ir->fns[i].sym, sym) == 0) return i;
	return NO_REG;
}

static uint32_t rel_guard (Destroyer *d, IRBuf *b, uint32_t val, const char *sym)
{
	IR *ir = d->ir;
	uint32_t skip;
	IRInstr j;

	if (!sym || strcmp(sym, "free") == 0) return NO_LABEL;
	skip = ir->label_count++;
	j = blank(IR_JZ);
	j.src1 = val;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	return skip;
}

static void rel_label (Destroyer *d, IRBuf *b, uint32_t skip)
{
	IRInstr l;

	if (skip == NO_LABEL) return;
	l = blank(IR_LABEL);
	l.target = skip;
	buf_push(d->ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static uint32_t rel_word_load (Destroyer *d, IRBuf *b, uint32_t addr, TypeId wt, uint64_t off)
{
	IR *ir = d->ir;
	uint32_t w = new_reg(ir, wt);
	IRInstr li = blank(IR_LD_PTR);

	li.dst = w;
	li.src1 = addr;
	li.imm64 = (int64_t)off;
	li.data_type = wt;
	buf_push(ir, b, &li, IR_ORIGIN_NONE, NO_REG);
	return w;
}

static uint32_t rel_addr_value (Destroyer *d, IRBuf *b, uint32_t ptr, TypeId ht)
{
	IR *ir = d->ir;
	uint32_t addr = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, addr, ptr, ht);
	return addr;
}

static void make_release_wide (Destroyer *d, IRBuf *b, uint32_t ptr, const char *sym, uint32_t fn)
{
	IR *ir = d->ir;
	IRFn *rf = ir->fns + fn;
	TypeId ht = ir->reg_types[ptr];
	uint32_t words = rf->param_count ? rf->param_count : 1;
	uint32_t *vals = arena_alloc(ir->arena, sizeof(uint32_t) * words);
	uint32_t addr = rel_addr_value(d, b, ptr, ht);
	uint32_t skip = NO_LABEL;
	uint64_t off = 0;

	for (uint32_t i = 0; i < words; i++) {
		TypeId wt = rf->reg_types ? rf->reg_types[i] : TYPE_i64;

		vals[i] = rel_word_load(d, b, addr, wt, off);
		off += 8;
	}
	if (rf->reg_types && type_kind(type_repr(rf->reg_types[0])) == TK_PTR)
		skip = rel_guard(d, b, vals[0], sym);
	for (uint32_t i = 0; i < words; i++) make_arg_ins(ir, b, vals[i], i);
	make_call_ins(ir, b, fn, words);
	rel_label(d, b, skip);
}

static void make_release (Destroyer *d, IRBuf *b, uint32_t ptr, const char *sym)
{
	IR *ir = d->ir;
	uint32_t fn = find_release(ir, sym);
	IRFn *rf;
	TypeId ht;
	TypeId p0;
	uint32_t val;
	uint32_t skip;

	if (fn == NO_REG) return;
	rf = ir->fns + fn;
	if (rf->param_count > 1) {
		make_release_wide(d, b, ptr, sym, fn);
		return;
	}
	ht = ir->reg_types[ptr];
	p0 = rf->reg_types ? rf->reg_types[0] : ht;
	val = ptr;
	if (types[ht].size > 8 && type_is_aggregate(ht)
			&& type_kind(type_repr(ht)) != TK_STRUCT
			&& (type_kind(type_repr(p0)) == TK_PTR || !rf->reg_types)) {
		uint32_t addr = rel_addr_value(d, b, ptr, ht);

		val = rel_word_load(d, b, addr, type_ptr_to(type_flat_element(ht)), 0);
	} else if (type_kind(type_repr(p0)) == TK_PTR && type_is_aggregate(ht)
			&& type_kind(type_repr(ht)) != TK_SLICE) {
		val = rel_addr_value(d, b, ptr, ht);
	}
	skip = rel_guard(d, b, val, sym);
	make_arg_ins(ir, b, val, 0);
	make_call_ins(ir, b, fn, 1);
	rel_label(d, b, skip);
}

static void make_pointee_release (Destroyer *d, IRBuf *b, uint32_t ptr, const char *sym)
{
	IR *ir = d->ir;
	uint32_t fn = find_release(ir, sym);

	if (fn == NO_REG) return;
	TypeId pt = type_repr(ir->reg_types[ptr]);
	TypeId pointee = type_kind(pt) == TK_PTR ? types[pt].base : TYPE_i64;
	uint32_t skip = ir->label_count++;
	uint32_t val = new_reg(ir, pointee);
	IRInstr i = blank(IR_LD_PTR);

	i.dst = val;
	i.src1 = ptr;
	i.data_type = pointee;
	IRInstr j = blank(IR_JZ);

	j.src1 = ptr;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	make_arg_ins(ir, b, val, 0);
	make_call_ins(ir, b, fn, 1);
	IRInstr l = blank(IR_LABEL);

	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static void make_ident (Destroyer *d, IRBuf *b, Insertion *ins)
{
	Ident *id = d->idents + ins->ident;
	IR *ir = d->ir;

	if (id->kind == IDENT_STACK) {
		uint32_t addr = new_reg(ir, TYPE_i64);

		make_addr_ins(ir, b, addr, ins->reg, ir->reg_types[ins->reg]);
		if (ins->off) {
			uint32_t c = new_reg(ir, TYPE_i64);
			uint32_t sum = new_reg(ir, TYPE_i64);
			IRInstr ci = blank(IR_CONST);
			IRInstr ai = blank(IR_ADD);

			ci.dst = c;
			ci.imm64 = ins->off;
			ci.data_type = TYPE_i64;
			buf_push(ir, b, &ci, IR_ORIGIN_NONE, NO_REG);
			ai.dst = sum;
			ai.src1 = addr;
			ai.src2 = c;
			ai.data_type = TYPE_i64;
			buf_push(ir, b, &ai, IR_ORIGIN_NONE, NO_REG);
			addr = sum;
		}
		make_destroy(d, b, id->destroy_sym, addr);
		return;
	}
	uint32_t ptr = ins->reg;

	if (ins->cell) {
		Ident *cid = d->idents + ins->ident;
		TypeId rt = ir->reg_types[ins->reg];

		if (!(types[rt].size > 8 && ins->off == 0 && !ident_pointee(cid)))
			ptr = make_cell_load(d, b, ins);
	}

	if (ident_pointee(id) || (ins->edge && id->pointee_owned)) {
		make_pointee_release(d, b, ptr, id->release_sym);
		return;
	}
	if (ident_destroy(id) || (ins->edge && id->destroy_sym != NO_SYMBOL && id->inited))
		make_destroy(d, b, id->destroy_sym, ptr);
	if (ident_owned(id) || (ins->edge && id->owned))
		make_release(d, b, ptr, id->release_sym);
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
	if (!ident_owned(id)) return;
	make_release(d, b, val, id->release_sym);
}

static uint32_t make_defer_value (Destroyer *d, IRBuf *b, Insertion *ins, IRDefer *df)
{
	IR *ir = d->ir;
	uint32_t val = new_reg(ir, df->var_type);
	IRInstr i = blank(IR_LD_PTR);

	if (ins->space == 1) {
		i.dst = val;
		i.src1 = ins->reg;
		i.imm64 = ins->off;
		i.data_type = df->var_type;
		buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
		return val;
	}
	uint32_t addr = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, addr, ins->reg, ir->reg_types[ins->reg]);
	i.dst = val;
	i.src1 = addr;
	i.imm64 = ins->off;
	i.data_type = df->var_type;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return val;
}

static void make_defer_body (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	IRDefer *df = ir->defers + ins->defer;
	uint32_t holder = ins->reg;

	if (ins->cell && !(ins->space == 0 && types[df->var_type].size > 8))
		holder = make_defer_value(d, b, ins, df);
	uint32_t map_count = ir->label_count;
	uint32_t *map = arena_alloc(ir->arena, sizeof(uint32_t) * (map_count ? map_count : 1));

	for (uint32_t i = 0; i < map_count; i++) map[i] = NO_LABEL;
	for (uint32_t k = 0; k < df->body_count; k++) {
		IRInstr *in = ir->instrs + df->body_start + k;

		if (in->op == IR_LABEL && in->target < map_count && map[in->target] == NO_LABEL)
			map[in->target] = ir->label_count++;
	}
	for (uint32_t k = 0; k < df->body_count; k++) {
		uint32_t at = df->body_start + k;
		IRInstr c = ir->instrs[at];

		if (c.op == IR_LABEL) c.target = map[c.target];
		else if ((c.op == IR_JMP || c.op == IR_JZ || c.op == IR_JNZ)
				&& c.target < map_count && map[c.target] != NO_LABEL)
			c.target = map[c.target];
		if (c.dst == df->var_reg) c.dst = holder;
		if (c.src1 == df->var_reg) c.src1 = holder;
		if (c.src2 == df->var_reg) c.src2 = holder;
		if (c.op == IR_SELECT && c.cond == df->var_reg) c.cond = holder;
		buf_push(ir, b, &c, ir->origins[at], ir->origin_ids[at]);
	}
}

static void make_point (Destroyer *d, IRBuf *b, uint32_t f, uint32_t k, uint32_t *pos, int *touched, int before)
{
	while (*pos < d->insert_count && d->inserts[*pos].fn == f
			&& d->inserts[*pos].point == k && d->inserts[*pos].before == before) {
		Ident *p = d->idents + d->inserts[*pos].ident;

		if (d->inserts[*pos].defer != NO_DEFER) {
			make_defer_body(d, b, d->inserts + *pos);
			*touched = 1;
		} else if (d->inserts[*pos].global) {
			make_global_ident(d, b, d->inserts + *pos);
			*touched = 1;
		} else if (ident_owned(p) || ident_destroy(p) || ident_pointee(p)
				|| d->inserts[*pos].edge) {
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