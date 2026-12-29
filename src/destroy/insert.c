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
	if (ir->addressed && root < ir->addressed_cap) ir->addressed[root] = 1;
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

static void make_destroy_guarded (Destroyer *d, IRBuf *b, uint32_t sym, uint32_t ptr)
{
	IR *ir = d->ir;
	uint32_t skip = ir->label_count++;
	IRInstr j = blank(IR_JZ);

	j.src1 = ptr;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	make_destroy(d, b, sym, ptr);
	IRInstr l = blank(IR_LABEL);

	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static TypeId any_destroy_fn_type (IR *ir)
{
	for (uint32_t i = 0; i < ir->symtab->count; i++) {
		uint32_t decl = ir->symtab->symbols[i].decl;

		if (decl == NO_NODE || decl >= ir->ast->count) continue;
		if (ir->ast->nodes[decl].flags & NODE_FLAG_DESTROY)
			return ir->symtab->symbols[i].fn_type;
	}
	return TYPE_ERROR;
}

static int class_can_dyn_destroy (Destroyer *d, TypeId cls)
{
	cls = type_canon(type_unconst_of(cls));
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	if (!types[cls].has_vtable || !types[cls].vtable_count) return 0;
	return any_destroy_fn_type(d->ir) != TYPE_ERROR;
}

static void dyn_call_guarded (Destroyer *d, IRBuf *b, uint32_t ptr, uint32_t callee, TypeId fn_type)
{
	IR *ir = d->ir;
	uint32_t skip = ir->label_count++;
	IRInstr j = blank(IR_JZ);

	j.src1 = callee;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	IRInstr arg = blank(IR_ARG);
	arg.src1 = ptr;
	arg.target = 0;
	buf_push(ir, b, &arg, IR_ORIGIN_NONE, NO_REG);
	IRInstr call = blank(IR_CALL_IND);
	call.dst = NO_REG;
	call.src1 = callee;
	call.target = types[fn_type].base;
	call.argc = 1;
	call.data_type = TYPE_VOID;
	buf_push(ir, b, &call, IR_ORIGIN_NONE, NO_REG);
	IRInstr l = blank(IR_LABEL);
	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static void make_destroy_dyn_ins (Destroyer *d, IRBuf *b, uint32_t ptr, TypeId cls)
{
	IR *ir = d->ir;

	cls = type_canon(type_unconst_of(cls));
	uint32_t sym = class_destroy_sym(d, cls);
	TypeId fn_type = sym != NO_SYMBOL && sym < ir->symtab->count
			? ir->symtab->symbols[sym].fn_type : any_destroy_fn_type(ir);

	if (fn_type == TYPE_ERROR || fn_type >= type_count) return;
	TypeId vptr_t = type_ptr_to(TYPE_VOID);
	uint32_t vptr = new_reg(ir, vptr_t);
	IRInstr ld = blank(IR_LD_PTR);

	ld.dst = vptr;
	ld.src1 = ptr;
	ld.imm64 = type_vptr_offset(cls);
	ld.data_type = vptr_t;
	buf_push(ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
	uint32_t callee = new_reg(ir, fn_type);

	ld = blank(IR_LD_PTR);
	ld.dst = callee;
	ld.src1 = vptr;
	ld.data_type = fn_type;
	buf_push(ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
	dyn_call_guarded(d, b, ptr, callee, fn_type);
}

static void make_destroy_dyn_guarded (Destroyer *d, IRBuf *b, uint32_t ptr, TypeId cls)
{
	IR *ir = d->ir;
	uint32_t skip = ir->label_count++;
	IRInstr j = blank(IR_JZ);

	j.src1 = ptr;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	make_destroy_dyn_ins(d, b, ptr, cls);
	IRInstr l = blank(IR_LABEL);

	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static TypeId ptr_class_type (IR *ir, uint32_t reg)
{
	TypeId t = type_repr(ir->reg_types[reg]);

	if (type_kind(t) == TK_PTR) t = type_repr(types[t].base);
	if (type_kind(t) != TK_CLASS) return TYPE_ERROR;
	return t;
}

static void make_heap_destroy (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id, uint32_t ptr)
{
	int snap = ins->guard != 0;
	uint32_t dsym = snap ? ins->snap_destroy : id->destroy_sym;
	TypeId cls = ptr_class_type(d->ir, ptr);
	int dyn = !id->concrete && class_can_dyn_destroy(d, cls);

	if (dyn && id->may_null) make_destroy_dyn_guarded(d, b, ptr, cls);
	else if (dyn) make_destroy_dyn_ins(d, b, ptr, cls);
	else if (id->may_null) make_destroy_guarded(d, b, dsym, ptr);
	else make_destroy(d, b, dsym, ptr);
}

static void make_global_scalar_destroy (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id, uint32_t val)
{
	IR *ir = d->ir;
	TypeId t = ir->reg_types[val];
	int use_snap = ins->edge && (ins->snap_owned || ins->snap_inited);
	uint32_t dsym = use_snap ? ins->snap_destroy : id->destroy_sym;
	TypeId rt = type_repr(t);
	TypeId pcls = type_kind(rt) == TK_PTR ? type_repr(types[rt].base) : TYPE_ERROR;
	int dyn = !use_snap && !id->concrete && pcls != TYPE_ERROR
			&& class_can_dyn_destroy(d, pcls);
	int guarded = id->may_null || ins->edge || ins->fn == ir->destroy_fn;

	if (dyn && guarded) make_destroy_dyn_guarded(d, b, val, pcls);
	else if (dyn) make_destroy_dyn_ins(d, b, val, pcls);
	else if (guarded) make_destroy_guarded(d, b, dsym, val);
	else make_destroy(d, b, dsym, val);
}

static uint32_t make_cell_load2 (Destroyer *d, IRBuf *b, Insertion *ins, uint32_t val, TypeId ptr_t)
{
	IR *ir = d->ir;
	uint32_t addr = new_reg(ir, TYPE_i64);
	uint32_t data = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, addr, ins->reg, ir->reg_types[ins->reg]);
	IRInstr i = blank(IR_LD_PTR);

	i.dst = data;
	i.src1 = addr;
	i.imm64 = 0;
	i.data_type = TYPE_i64;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	i.dst = val;
	i.src1 = data;
	i.imm64 = ins->off;
	i.data_type = ptr_t;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return val;
}

static uint32_t make_cell_load (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	Ident *id = d->idents + ins->ident;
	TypeId root_t = ir->reg_types[ins->reg];
	TypeId ptr_t = id->cell_type ? id->cell_type : type_ptr_to(types[root_t].base);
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
	if (ins->space == 2) return make_cell_load2(d, b, ins, val, ptr_t);
	uint32_t addr = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, addr, ins->reg, root_t);
	i.dst = val;
	i.src1 = addr;
	i.imm64 = ins->off;
	i.data_type = ptr_t;
	buf_push(ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return val;
}

static uint32_t rel_hash (const char *sym, uint32_t len)
{
	uint32_t h = 2166136261u;

	for (uint32_t i = 0; i < len; i++)
		h = (h ^ (uint8_t)sym[i]) * 16777619u;
	h ^= h >> 15;
	return h;
}

static void rel_index_insert (Destroyer *d, uint32_t i)
{
	IR *ir = d->ir;

	if (!ir->fns[i].sym) return;
	uint32_t at = rel_hash(ir->fns[i].sym, strlen(ir->fns[i].sym))
		& (d->rel_index_cap - 1);
	while (d->rel_index[at]) at = (at + 1) & (d->rel_index_cap - 1);
	d->rel_index[at] = i + 1;
}

static void rel_index_build (Destroyer *d)
{
	IR *ir = d->ir;
	uint32_t cap = 16;

	while (cap < ir->fn_count * 2 + 128) cap <<= 1;
	d->rel_index_cap = cap;
	d->rel_index_count = 0;
	d->rel_index = arena_alloc(ir->arena, sizeof(uint32_t) * cap);
	memset(d->rel_index, 0, sizeof(uint32_t) * cap);
	while (d->rel_index_count < ir->fn_count)
		rel_index_insert(d, d->rel_index_count++);
}

uint32_t destroy_fn_by_sym (Destroyer *d, const char *sym, uint32_t len)
{
	IR *ir = d->ir;

	if (!d->rel_index || d->rel_index_count > ir->fn_count)
		rel_index_build(d);
	else if (d->rel_index_count < ir->fn_count) {
		if ((d->rel_index_count + 2) * 2 > d->rel_index_cap)
			rel_index_build(d);
		else
			while (d->rel_index_count < ir->fn_count)
				rel_index_insert(d, d->rel_index_count++);
	}
	uint32_t at = rel_hash(sym, len) & (d->rel_index_cap - 1);

	while (d->rel_index[at]) {
		uint32_t f = d->rel_index[at] - 1;

		if (strlen(ir->fns[f].sym) == len && memcmp(ir->fns[f].sym, sym, len) == 0)
			return f;
		at = (at + 1) & (d->rel_index_cap - 1);
	}
	return NO_REG;
}

static uint32_t find_release (Destroyer *d, const char *sym)
{
	if (!sym || strcmp(sym, "free") == 0) return ir_libc_fn(d->ir, 1);
	return destroy_fn_by_sym(d, sym, strlen(sym));
}

static void release_missing (Destroyer *d, const Insertion *ins, const char *sym)
{
	Ident *id = d->idents + ins->ident;
	uint16_t line = id->birth_line ? id->birth_line : 1;
	uint16_t col = id->birth_col ? id->birth_col : 1;

	error_report(d->sema->err, ERR_ERROR, (ErrorLoc){ line, col, 1 },
			"release function '%s' not found; ownership leak", sym ? sym : "?");
}

static uint32_t rel_guard (Destroyer *d, IRBuf *b, uint32_t val, const char *sym)
{
	IR *ir = d->ir;

	if (!sym || strcmp(sym, "free") == 0) return NO_LABEL;
	uint32_t skip = ir->label_count++;
	IRInstr j = blank(IR_JZ);
	j.src1 = val;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	return skip;
}

static void rel_label (Destroyer *d, IRBuf *b, uint32_t skip)
{
	if (skip == NO_LABEL) return;
	IRInstr l = blank(IR_LABEL);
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

static int32_t *syn_make_map (Destroyer *d, IRFn *rf, uint32_t *vals, uint32_t nvals)
{
	IR *ir = d->ir;
	uint32_t count = rf->reg_count ? rf->reg_count : 1;
	int32_t *map = arena_alloc(ir->arena, sizeof(int32_t) * count);

	for (uint32_t i = 0; i < rf->reg_count; i++) map[i] = -1;
	for (uint32_t k = 0; k < rf->count; k++) {
		IRInstr *in = ir->instrs + rf->start + k;

		if (in->op != IR_PARAM) break;
		if (in->target < nvals && in->dst < rf->reg_count)
			map[in->dst] = (int32_t)vals[in->target];
	}
	return map;
}

static void syn_clone_body (Destroyer *d, IRBuf *b, IRFn *rf, int32_t *map)
{
	IR *ir = d->ir;
	CloneSpec cs = { .ir = ir, .b = b, .mode = 1, .regmap = map,
			.regmap_count = rf->reg_count, .regtypes = rf->reg_types,
			.origin_from_src = 1, .skip_param_ret = 1 };

	clone_range(&cs, ir->instrs + rf->start, ir->origins + rf->start,
			ir->origin_ids + rf->start, rf->count);
}

typedef struct RelCall {
	Destroyer *d;
	IRBuf *b;
	uint32_t ptr;
	const char *sym;
	const Insertion *ins;
	uint32_t fn;
} RelCall;

static void make_release_wide (RelCall *rc)
{
	Destroyer *d = rc->d;
	IRBuf *b = rc->b;
	uint32_t ptr = rc->ptr;
	const char *sym = rc->sym;
	uint32_t fn = rc->fn;
	IR *ir = d->ir;
	IRFn *rf = ir->fns + fn;
	TypeId ht = ir->reg_types[ptr];
	uint32_t words = rf->param_count ? rf->param_count : 1;
	uint32_t *vals = arena_alloc(ir->arena, sizeof(uint32_t) * words);
	uint32_t addr = rel_addr_value(d, b, ptr, ht);
	uint64_t off = 0;

	for (uint32_t i = 0; i < words; i++) {
		TypeId wt = rf->reg_types ? rf->reg_types[i] : TYPE_i64;

		vals[i] = rel_word_load(d, b, addr, wt, off);
		off += 8;
	}
	uint32_t skip = NO_LABEL;

	if (rf->reg_types && type_kind(type_repr(rf->reg_types[0])) == TK_PTR)
		skip = rel_guard(d, b, vals[0], sym);
	if ((rf->is_syn && !rf->is_pub)) {
		syn_clone_body(d, b, rf, syn_make_map(d, rf, vals, words));
	} else {
		for (uint32_t i = 0; i < words; i++) make_arg_ins(ir, b, vals[i], i);
		make_call_ins(ir, b, fn, words);
	}
	rel_label(d, b, skip);
}

static uint32_t release_value (Destroyer *d, IRBuf *b, RelCall *rc, IRFn *rf)
{
	uint32_t ptr = rc->ptr;
	TypeId ht = d->ir->reg_types[ptr];
	TypeId p0 = rf->reg_types ? rf->reg_types[0] : ht;

	if (types[ht].size > 8 && type_is_aggregate(ht)
			&& type_kind(type_repr(ht)) != TK_STRUCT
			&& (type_kind(type_repr(p0)) == TK_PTR || !rf->reg_types)) {
		uint32_t addr = rel_addr_value(d, b, ptr, ht);

		return rel_word_load(d, b, addr, type_ptr_to(type_flat_element(ht)), 0);
	}
	if (type_kind(type_repr(p0)) == TK_PTR && type_is_aggregate(ht)
			&& type_kind(type_repr(ht)) != TK_SLICE)
		return rel_addr_value(d, b, ptr, ht);
	return ptr;
}

static void make_release (RelCall *rc)
{
	Destroyer *d = rc->d;
	IRBuf *b = rc->b;
	const char *sym = rc->sym;
	const Insertion *ins = rc->ins;
	IR *ir = d->ir;
	uint32_t fn = find_release(d, sym);

	if (fn == NO_REG) {
		release_missing(d, ins, sym);
		return;
	}
	IRFn *rf = ir->fns + fn;

	if (rf->param_count > 1) {
		RelCall wc = *rc;

		wc.fn = fn;
		make_release_wide(&wc);
		return;
	}
	uint32_t val = release_value(d, b, rc, rf);
	uint32_t skip = rel_guard(d, b, val, sym);

	if ((rf->is_syn && !rf->is_pub)) {
		uint32_t vals[1] = { val };

		syn_clone_body(d, b, rf, syn_make_map(d, rf, vals, 1));
	} else {
		make_arg_ins(ir, b, val, 0);
		make_call_ins(ir, b, fn, 1);
	}
	rel_label(d, b, skip);
}

static void make_rel_call (Destroyer *d, IRBuf *b, const char *sym, const Insertion *ins, uint32_t ptr)
{
	RelCall rc = { .d = d, .b = b, .ptr = ptr };

	rc.sym = sym;
	rc.ins = ins;
	make_release(&rc);
}

static void make_pointee_release (Destroyer *d, IRBuf *b, uint32_t ptr, const char *sym, const Insertion *ins)
{
	IR *ir = d->ir;
	uint32_t fn = find_release(d, sym);

	if (fn == NO_REG) {
		release_missing(d, ins, sym);
		return;
	}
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
	{
		Ident *id = d->idents + ins->ident;

		if (id->inited && id->destroy_sym != NO_SYMBOL)
			make_destroy_guarded(d, b, id->destroy_sym, val);
	}
	make_arg_ins(ir, b, val, 0);
	make_call_ins(ir, b, fn, 1);
	IRInstr l = blank(IR_LABEL);

	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static uint32_t sweep_const (Destroyer *d, IRBuf *b, int64_t v)
{
	IRInstr i = blank(IR_CONST);
	uint32_t r = new_reg(d->ir, TYPE_i64);

	i.dst = r;
	i.imm64 = v;
	i.data_type = TYPE_i64;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return r;
}

typedef struct SweepBinSpec {
	Destroyer *d;
	IRBuf *b;
	uint8_t op;
	uint32_t dst;
	uint32_t a;
	uint32_t c;
} SweepBinSpec;

static void sweep_bin (SweepBinSpec *sp)
{
	IRInstr i = blank(sp->op);

	i.dst = sp->dst;
	i.src1 = sp->a;
	i.src2 = sp->c;
	i.data_type = TYPE_i64;
	buf_push(sp->d->ir, sp->b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void sweep_jump (Destroyer *d, IRBuf *b, uint8_t op, uint32_t src, uint32_t label)
{
	IRInstr i = blank(op);

	i.src1 = src;
	i.target = label;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void sweep_label (Destroyer *d, IRBuf *b, uint32_t label)
{
	IRInstr i = blank(IR_LABEL);

	i.target = label;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

typedef struct SweepCtx {
	Destroyer *d;
	IRBuf *b;
	Insertion *ins;
	Ident *id;
	TypeId elem;
	uint32_t base;
	uint32_t idx;
	uint32_t eszr;
	uint32_t lnext;
} SweepCtx;

typedef struct SweepClassCtx {
	Destroyer *d;
	IRBuf *b;
	Ident *id;
	uint32_t base;
	uint32_t idx;
	uint32_t eszr;
} SweepClassCtx;

static void sweep_one (SweepCtx *cx)
{
	Destroyer *d = cx->d;
	IR *ir = d->ir;
	uint32_t off = new_reg(ir, TYPE_i64);

	SweepBinSpec sp = { .d = d, .b = cx->b, .op = IR_MUL, .dst = off,
			.a = cx->idx, .c = cx->eszr };

	sweep_bin(&sp);
	uint32_t addr = new_reg(ir, TYPE_i64);

	sp = (SweepBinSpec){ .d = d, .b = cx->b, .op = IR_ADD, .dst = addr,
			.a = cx->base, .c = off };
	sweep_bin(&sp);
	uint32_t val = new_reg(ir, cx->elem);
	IRInstr ld = blank(IR_LD_PTR);

	ld.dst = val;
	ld.src1 = addr;
	ld.data_type = cx->elem;
	buf_push(ir, cx->b, &ld, IR_ORIGIN_NONE, NO_REG);
	sweep_jump(d, cx->b, IR_JZ, val, cx->lnext);
	RelCall rc = { .d = d, .b = cx->b, .ptr = val };

	rc.sym = cx->id->release_sym;
	rc.ins = cx->ins;
	make_release(&rc);
	sweep_label(d, cx->b, cx->lnext);
}

static void make_sweep (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	Ident *id = d->idents + ins->ident;
	TypeId rt = ir->reg_types[ins->reg];
	TypeId elem = type_repr(types[rt].base);
	uint64_t esz = types[elem].size;
	uint64_t count = types[rt].count;

	if (!esz || !count) return;
	uint32_t base = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, base, ins->reg, rt);
	uint32_t idx = new_reg(ir, TYPE_i64);
	uint32_t cnt = sweep_const(d, b, (int64_t)count);
	uint32_t eszr = sweep_const(d, b, (int64_t)esz);
	uint32_t one = sweep_const(d, b, 1);
	uint32_t ltop = ir->label_count++;
	uint32_t lend = ir->label_count++;
	uint32_t lnext = ir->label_count++;
	SweepBinSpec sp = { .d = d, .b = b, .op = IR_MOVE, .dst = idx, .a = cnt, .c = NO_REG };

	sweep_bin(&sp);
	sweep_label(d, b, ltop);
	sweep_jump(d, b, IR_JZ, idx, lend);
	sp = (SweepBinSpec){ .d = d, .b = b, .op = IR_SUB, .dst = idx, .a = idx, .c = one };
	sweep_bin(&sp);
	SweepCtx cx = { .d = d, .b = b, .ins = ins, .id = id, .elem = elem,
			.base = base, .idx = idx, .eszr = eszr, .lnext = lnext };

	sweep_one(&cx);
	sweep_jump(d, b, IR_JMP, NO_REG, ltop);
	sweep_label(d, b, lend);
}

static void sweep_class_one (SweepClassCtx *cx)
{
	IR *ir = cx->d->ir;
	uint32_t off = new_reg(ir, TYPE_i64);

	SweepBinSpec sp = { .d = cx->d, .b = cx->b, .op = IR_MUL, .dst = off,
			.a = cx->idx, .c = cx->eszr };

	sweep_bin(&sp);
	uint32_t addr = new_reg(ir, TYPE_i64);

	sp = (SweepBinSpec){ .d = cx->d, .b = cx->b, .op = IR_ADD, .dst = addr,
			.a = cx->base, .c = off };
	sweep_bin(&sp);
	make_destroy(cx->d, cx->b, cx->id->destroy_sym, addr);
}

static uint64_t sweep_class_count (TypeId rt)
{
	uint64_t count = 1;
	TypeId walk = rt;

	while (type_kind(walk) == TK_ARRAY) {
		count *= types[walk].count ? types[walk].count : 1;
		walk = types[walk].base;
	}
	return count;
}

static void make_sweep_class (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	Ident *id = d->idents + ins->ident;
	TypeId rt = type_repr(ir->reg_types[ins->reg]);
	TypeId elem = type_flat_element(rt);
	uint64_t esz = types[elem].size;
	uint64_t count = sweep_class_count(rt);

	if (!esz || !count || id->destroy_sym == NO_SYMBOL) return;
	uint32_t base = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, base, ins->reg, rt);
	uint32_t idx = new_reg(ir, TYPE_i64);
	uint32_t cnt = sweep_const(d, b, (int64_t)count);
	uint32_t eszr = sweep_const(d, b, (int64_t)esz);
	uint32_t one = sweep_const(d, b, 1);
	uint32_t ltop = ir->label_count++;
	uint32_t lend = ir->label_count++;
	SweepBinSpec sp = { .d = d, .b = b, .op = IR_MOVE, .dst = idx, .a = cnt, .c = NO_REG };

	sweep_bin(&sp);
	sweep_label(d, b, ltop);
	sweep_jump(d, b, IR_JZ, idx, lend);
	sp = (SweepBinSpec){ .d = d, .b = b, .op = IR_SUB, .dst = idx, .a = idx, .c = one };
	sweep_bin(&sp);
	SweepClassCtx cx = { .d = d, .b = b, .id = id, .base = base,
			.idx = idx, .eszr = eszr };

	sweep_class_one(&cx);
	sweep_jump(d, b, IR_JMP, NO_REG, ltop);
	sweep_label(d, b, lend);
}

static uint32_t make_space2_base (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	uint32_t desc = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, desc, ins->reg, ir->reg_types[ins->reg]);
	uint32_t data = new_reg(ir, TYPE_i64);
	IRInstr li = blank(IR_LD_PTR);
	li.dst = data;
	li.src1 = desc;
	li.imm64 = 0;
	li.data_type = TYPE_i64;
	buf_push(ir, b, &li, IR_ORIGIN_NONE, NO_REG);
	return data;
}

static void emit_field_list (Destroyer *d, IRBuf *b, int32_t owner_id, uint32_t base_addr);
static uint32_t field_addr_plus (Destroyer *d, IRBuf *b, uint32_t base, int64_t off);

static void emit_field_ptr (Destroyer *d, IRBuf *b, int32_t fid, uint32_t addr)
{
	Ident *fp = d->idents + fid;
	TypeId ft = type_repr(fp->field_type);
	IR *ir = d->ir;
	uint32_t val = new_reg(ir, ft);
	IRInstr ld = blank(IR_LD_PTR);

	ld.dst = val;
	ld.src1 = addr;
	ld.imm64 = 0;
	ld.data_type = ft;
	buf_push(ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
	uint32_t skip = ir->label_count++;
	IRInstr j = blank(IR_JZ);

	j.src1 = val;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	if (fp->inited && (fp->destroy_sym != NO_SYMBOL || fp->dyn_destroy)
			&& !fp->dropped && !fp->released) {
		Insertion tmp = {0};

		tmp.ident = (uint32_t)fid;
		tmp.fn = fp->fn;
		make_heap_destroy(d, b, &tmp, fp, val);
	}
	if (fp->owned && !fp->dropped && !fp->released && fp->release_sym) {
		RelCall rc = { .d = d, .b = b, .ptr = val, .sym = fp->release_sym };

		rc.ins = NULL;
		make_release(&rc);
	}
	emit_field_list(d, b, fid, val);
	IRInstr l = blank(IR_LABEL);

	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static void emit_field_list (Destroyer *d, IRBuf *b, int32_t owner_id, uint32_t base_addr)
{
	if (owner_id < 0 || (uint32_t)owner_id >= d->ident_count) return;
	for (int32_t f = d->idents[owner_id].field_child; f >= 0;
			f = d->idents[f].field_next) {
		Ident *fp = d->idents + f;
		TypeId ft = type_repr(fp->field_type);
		uint32_t faddr = field_addr_plus(d, b, base_addr, fp->field_off);

		if (type_kind(ft) == TK_CLASS) {
			if (fp->destroy_sym != NO_SYMBOL)
				make_destroy(d, b, fp->destroy_sym, faddr);
			emit_field_list(d, b, f, faddr);
		} else if (type_kind(ft) == TK_PTR || type_kind(ft) == TK_SLICE) {
			emit_field_ptr(d, b, f, faddr);
		}
	}
}

static TypeId pre_param_type (Destroyer *d, uint32_t fn, uint32_t slot)
{
	IRFn *rf = d->ir->fns + fn;

	for (uint32_t k = 0; k < rf->count; k++) {
		IRInstr *in = d->ir->instrs + rf->start + k;

		if (in->op != IR_PARAM) break;
		if (in->target == slot) return in->data_type;
	}
	return TYPE_u64;
}

static uint32_t pre_load_word (Destroyer *d, IRBuf *b, uint32_t fn, uint32_t slot, uint32_t ptr)
{
	TypeId wt = pre_param_type(d, fn, slot);
	uint32_t r = new_reg(d->ir, wt);
	IRInstr ld = blank(IR_LD_PTR);

	ld.dst = r;
	ld.src1 = ptr;
	ld.imm64 = (int64_t)(slot * 8);
	ld.data_type = wt;
	buf_push(d->ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
	return r;
}

static void make_pre_call (Destroyer *d, IRBuf *b, Insertion *ins, PreRelease *pr, uint32_t ptr)
{
	const char *sym = pr->sym;

	if (!sym) return;
	uint32_t fn = find_release(d, sym);

	if (fn == NO_REG) {
		release_missing(d, ins, sym);
		return;
	}
	if (type_kind(type_repr(pr->val_type)) == TK_CLASS) {
		IRFn *rf = d->ir->fns + fn;
		uint32_t words = struct_eightbytes(pr->val_type);

		if (!words) words = rf->param_count ? rf->param_count : 1;
		if (words > 4) words = 4;
		uint32_t vals[4] = {0};

		for (uint32_t i = 0; i < words; i++)
			vals[i] = pre_load_word(d, b, fn, i, ptr);
		if (rf->is_syn && !rf->is_pub) {
			syn_clone_body(d, b, rf, syn_make_map(d, rf, vals, words));
		} else {
			for (uint32_t i = 0; i < words; i++) make_arg_ins(d->ir, b, vals[i], i);
			make_call_ins(d->ir, b, fn, words);
		}
		return;
	}
	make_rel_call(d, b, sym, ins, ptr);
}

static void emit_pre_entry (Destroyer *d, IRBuf *b, Insertion *ins, PreRelease *pr, uint32_t ptr)
{
	if (pr->guard_reg == NO_REG) {
		make_pre_call(d, b, ins, pr, ptr);
		return;
	}
	IR *ir = d->ir;
	uint32_t cnt = new_reg(ir, TYPE_i64);
	IRInstr mv = blank(IR_MOVE);

	mv.dst = cnt;
	mv.src1 = pr->guard_reg;
	mv.data_type = TYPE_i64;
	buf_push(ir, b, &mv, IR_ORIGIN_NONE, NO_REG);
	uint32_t skip = ir->label_count++;
	uint32_t top = ir->label_count++;

	sweep_jump(d, b, IR_JZ, cnt, skip);
	sweep_label(d, b, top);
	make_pre_call(d, b, ins, pr, ptr);
	uint32_t one = sweep_const(d, b, 1);
	SweepBinSpec sp = { .d = d, .b = b, .op = IR_SUB, .dst = cnt, .a = cnt, .c = one };

	sweep_bin(&sp);
	sweep_jump(d, b, IR_JNZ, cnt, top);
	sweep_label(d, b, skip);
}

static void emit_pre_mode (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id, uint32_t ptr, int mode)
{
	for (int32_t e = id->pre_release; e >= 0; e = d->pre_releases[e].next) {
		PreRelease *pr = d->pre_releases + e;

		if (mode == 1 && pr->releases) continue;
		if (mode == 2 && !pr->releases) continue;
		emit_pre_entry(d, b, ins, pr, ptr);
	}
}

static PreRelease *first_release_pre (Destroyer *d, Ident *id)
{
	for (int32_t e = id->pre_release; e >= 0; e = d->pre_releases[e].next) {
		PreRelease *pr = d->pre_releases + e;

		if (pr->releases) return pr;
	}
	return NULL;
}

typedef struct PreEmitCtx {
	Destroyer *d;
	IRBuf *b;
	Insertion *ins;
	Ident *id;
	uint32_t ptr;
} PreEmitCtx;

enum { PRE_RUN_NORMAL = 0, PRE_GUARDED = 1, PRE_DONE = 2 };

static int emit_pre_branch (PreEmitCtx *cx, uint32_t *done)
{
	PreRelease *rel = first_release_pre(cx->d, cx->id);

	emit_pre_mode(cx->d, cx->b, cx->ins, cx->id, cx->ptr, 1);
	if (!rel) return PRE_RUN_NORMAL;
	if (rel->guard_reg == NO_REG) {
		emit_pre_entry(cx->d, cx->b, cx->ins, rel, cx->ptr);
		return PRE_DONE;
	}
	uint32_t normal = cx->d->ir->label_count++;
	IRInstr j = blank(IR_JZ);

	*done = cx->d->ir->label_count++;
	j.src1 = rel->guard_reg;
	j.target = normal;
	buf_push(cx->d->ir, cx->b, &j, IR_ORIGIN_NONE, NO_REG);
	emit_pre_entry(cx->d, cx->b, cx->ins, rel, cx->ptr);
	sweep_jump(cx->d, cx->b, IR_JMP, NO_REG, *done);
	sweep_label(cx->d, cx->b, normal);
	return PRE_GUARDED;
}

static uint32_t make_cell_addr (Destroyer *d, IRBuf *b, Insertion *ins);

static uint32_t field_addr_plus (Destroyer *d, IRBuf *b, uint32_t base, int64_t off)
{
	IR *ir = d->ir;

	if (!off) return base;
	uint32_t c = new_reg(ir, TYPE_i64);
	IRInstr ci = blank(IR_CONST);

	ci.dst = c;
	ci.imm64 = off;
	ci.data_type = TYPE_i64;
	buf_push(ir, b, &ci, IR_ORIGIN_NONE, NO_REG);
	uint32_t sum = new_reg(ir, TYPE_i64);
	IRInstr ai = blank(IR_ADD);

	ai.dst = sum;
	ai.src1 = base;
	ai.src2 = c;
	ai.data_type = TYPE_i64;
	buf_push(ir, b, &ai, IR_ORIGIN_NONE, NO_REG);
	return sum;
}

static void make_fields_only_ins (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id)
{
	uint32_t base;

	if (ins->cell)
		base = make_cell_addr(d, b, ins);
	else if (id->kind == IDENT_STACK) {
		base = new_reg(d->ir, TYPE_i64);
		make_addr_ins(d->ir, b, base, ins->reg, d->ir->reg_types[ins->reg]);
		if (ins->off) base = field_addr_plus(d, b, base, ins->off);
	} else base = ins->reg;
	emit_field_list(d, b, (int32_t)(id - d->idents), base);
}

static uint32_t stack_ident_addr (Destroyer *d, IRBuf *b, Insertion *ins)
{
	if (ins->space == 2) return make_space2_base(d, b, ins);
	if (ins->space == 1) return ins->reg;
	IR *ir = d->ir;
	uint32_t addr = new_reg(ir, TYPE_i64);

	make_addr_ins(ir, b, addr, ins->reg, ir->reg_types[ins->reg]);
	return addr;
}

static void make_stack_ident_ins (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id)
{
	if (ins->skip_destroy && id->field_child < 0) return;
	uint32_t addr = stack_ident_addr(d, b, ins);

	addr = field_addr_plus(d, b, addr, ins->off);
	if (ins->skip_destroy) {
		emit_field_list(d, b, (int32_t)(id - d->idents), addr);
		return;
	}
	if (id->dropped || id->released) {
		make_destroy(d, b, id->destroy_sym, addr);
		emit_field_list(d, b, (int32_t)(id - d->idents), addr);
		return;
	}
	PreEmitCtx cx = { .d = d, .b = b, .ins = ins, .id = id, .ptr = addr };
	uint32_t done = NO_LABEL;
	int branch = emit_pre_branch(&cx, &done);

	if (branch == PRE_DONE) return;
	make_destroy(d, b, id->destroy_sym, addr);
	emit_field_list(d, b, (int32_t)(id - d->idents), addr);
	if (branch == PRE_GUARDED) sweep_label(d, b, done);
}

static int reg_has_other_row (Destroyer *d, const Insertion *self, uint32_t reg)
{
	for (uint32_t i = 0; i < d->insert_count; i++) {
		const Insertion *in = d->inserts + i;

		if (in == self || in->fn != self->fn || in->reg != reg) continue;
		if (in->global || in->defer != NO_DEFER || in->pre_only
				|| in->fields_only || in->dyn_kill || in->skip_destroy)
			continue;
		return 1;
	}
	return 0;
}

static int heap_neutralize (Destroyer *d, Insertion *ins, Ident *id)
{
	IR *ir = d->ir;

	if (ins->cell || ins->guard || ins->fields_only || ins->pre_only || ins->dyn_kill)
		return 0;
	if (ins->reg >= ir->reg_count) return 0;
	if (id->kind != IDENT_HEAP) return 0;
	if (!id->owned && !id->pointee_owned && !id->inited
			&& !id->released && !id->dropped) return 0;
	TypeKind k = type_kind(type_repr(ir->reg_types[ins->reg]));

	if (k != TK_PTR && k != TK_SLICE && k != TK_CLASS) return 0;
	if (reg_has_other_row(d, ins, ins->reg)) return 1;
	if (id->home_reg != NO_REG && id->home_reg < ir->reg_count
			&& reg_has_other_row(d, ins, id->home_reg))
		return 1;
	return 0;
}

static int heap_can_destroy (const Insertion *ins, const Ident *id, uint32_t dsym)
{
	if (ins->guard) return ins->snap_inited && dsym != NO_SYMBOL;
	return ident_destroy(id)
			|| (ins->edge && id->destroy_sym != NO_SYMBOL && id->inited);
}

static int heap_can_owned (const Insertion *ins, const Ident *id)
{
	if (ins->guard) return ins->snap_owned;
	return ident_owned(id) || (ins->edge && id->owned)
			|| (ins->skip_destroy && id->owned);
}

static uint32_t heap_ptr_load (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id)
{
	if (!ins->cell) return ins->reg;
	uint32_t rfn = find_release(d, id->release_sym);
	int wide = id->cell_type && types[id->cell_type].size > 8;

	if (rfn != NO_REG && d->ir->fns[rfn].param_count > 1) wide = 1;
	if (wide && !ident_pointee(id)) return ins->reg;
	return make_cell_load(d, b, ins);
}

static uint32_t heap_guard_zero (Destroyer *d, IRBuf *b, uint32_t ptr, int neutralize)
{
	if (!neutralize) return NO_LABEL;
	uint32_t skip = d->ir->label_count++;
	IRInstr j = blank(IR_JZ);

	j.src1 = ptr;
	j.target = skip;
	buf_push(d->ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	return skip;
}

static void heap_emit_fields (Destroyer *d, IRBuf *b, Ident *id, uint32_t ptr)
{
	if (id->field_child < 0) return;
	uint32_t skip = NO_LABEL;

	if (id->may_null) {
		skip = d->ir->label_count++;
		IRInstr j = blank(IR_JZ);

		j.src1 = ptr;
		j.target = skip;
		buf_push(d->ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	}
	emit_field_list(d, b, (int32_t)(id - d->idents), ptr);
	if (skip != NO_LABEL) {
		IRInstr l = blank(IR_LABEL);

		l.target = skip;
		buf_push(d->ir, b, &l, IR_ORIGIN_NONE, NO_REG);
	}
}

static void heap_emit_clear_reg (IR *ir, IRBuf *b, uint32_t dst, uint32_t zero)
{
	TypeKind dk = type_kind(type_repr(ir->reg_types[dst]));

	if (dk != TK_PTR && dk != TK_SLICE && dk != TK_CLASS) return;
	IRInstr mv = blank(IR_MOVE);

	mv.dst = dst;
	mv.src1 = zero;
	mv.data_type = ir->reg_types[dst];
	buf_push(ir, b, &mv, IR_ORIGIN_NONE, NO_REG);
}

static void heap_emit_neutralize (Destroyer *d, IRBuf *b, Ident *id, uint32_t ptr, uint32_t nskip)
{
	IR *ir = d->ir;
	uint32_t zero = new_reg(ir, TYPE_i64);
	IRInstr ci = blank(IR_CONST);

	ci.dst = zero;
	ci.imm64 = 0;
	ci.data_type = TYPE_i64;
	buf_push(ir, b, &ci, IR_ORIGIN_NONE, NO_REG);
	uint32_t home = id->home_reg;

	heap_emit_clear_reg(ir, b, ptr, zero);
	if (home < ir->reg_count && home != NO_REG && home != ptr)
		heap_emit_clear_reg(ir, b, home, zero);
	IRInstr l = blank(IR_LABEL);

	l.target = nskip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static void heap_emit_destroy_release (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id, uint32_t ptr)
{
	int snap = ins->guard != 0;
	uint32_t dsym = snap ? ins->snap_destroy : id->destroy_sym;
	const char *rsym = snap ? ins->snap_release : id->release_sym;

	if (!ins->skip_destroy && heap_can_destroy(ins, id, dsym))
		make_heap_destroy(d, b, ins, id, ptr);
	heap_emit_fields(d, b, id, ptr);
	if (heap_can_owned(ins, id)) make_rel_call(d, b, rsym, ins, ptr);
}

static void make_heap_ident_ins (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id)
{
	if (ins->skip_destroy && ident_pointee(id)) return;
	uint32_t ptr = heap_ptr_load(d, b, ins, id);
	int neutralize = heap_neutralize(d, ins, id);
	uint32_t nskip = heap_guard_zero(d, b, ptr, neutralize);
	int active = !ins->skip_destroy && !id->dropped && !id->released;
	PreRelease *rel = active ? first_release_pre(d, id) : NULL;
	int branch = PRE_RUN_NORMAL;
	uint32_t done = NO_LABEL;

	if (active && rel && !ident_pointee(id) && !(ins->edge && id->pointee_owned)) {
		PreEmitCtx cx = { .d = d, .b = b, .ins = ins, .id = id, .ptr = ptr };

		branch = emit_pre_branch(&cx, &done);
	} else if (active) emit_pre_mode(d, b, ins, id, ptr, 0);
	if (branch == PRE_DONE) return;
	if (ident_pointee(id) || (ins->edge && id->pointee_owned)) {
		make_pointee_release(d, b, ptr, id->release_sym, ins);
		return;
	}
	heap_emit_destroy_release(d, b, ins, id, ptr);
	if (branch == PRE_GUARDED) sweep_label(d, b, done);
	if (neutralize) heap_emit_neutralize(d, b, id, ptr, nskip);
}

static void make_slot_kill_ptr (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	uint32_t val = new_reg(ir, ins->dyn_type);
	IRInstr ld = blank(IR_LD_PTR);
	uint32_t skip = ir->label_count++;
	IRInstr j = blank(IR_JZ);

	ld.dst = val;
	ld.src1 = ins->dyn_reg;
	ld.imm64 = 0;
	ld.data_type = ins->dyn_type;
	buf_push(ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
	j.src1 = val;
	j.target = skip;
	buf_push(ir, b, &j, IR_ORIGIN_NONE, NO_REG);
	TypeId rt = type_repr(ins->dyn_type);
	TypeId cls = type_kind(rt) == TK_PTR ? type_repr(types[rt].base) : TYPE_ERROR;

	if (cls != TYPE_ERROR && type_kind(cls) == TK_CLASS
			&& class_can_dyn_destroy(d, cls))
		make_destroy_dyn_ins(d, b, val, cls);
	else if (ins->snap_destroy != NO_SYMBOL)
		make_destroy(d, b, ins->snap_destroy, val);
	if (ins->snap_release) {
		RelCall rc = { .d = d, .b = b, .ptr = val };

		rc.sym = ins->snap_release;
		rc.ins = ins;
		make_release(&rc);
	}
	IRInstr l = blank(IR_LABEL);

	l.target = skip;
	buf_push(ir, b, &l, IR_ORIGIN_NONE, NO_REG);
}

static void make_dyn_kill (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id)
{
	IR *ir = d->ir;
	if (ins->dyn_kill == 3) {
		if (ins->snap_destroy != NO_SYMBOL)
			make_destroy(d, b, ins->snap_destroy, ins->dyn_reg);
		return;
	}
	if (ins->dyn_kill == 2) {
		make_slot_kill_ptr(d, b, ins);
		return;
	}
	uint32_t val = new_reg(ir, ins->dyn_type);
	IRInstr ld = blank(IR_LD_PTR);
	ld.dst = val;
	ld.src1 = ins->dyn_reg;
	ld.imm64 = 0;
	ld.data_type = ins->dyn_type;
	buf_push(ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
	if (id->destroy_sym != NO_SYMBOL)
		make_destroy_guarded(d, b, id->destroy_sym, val);
	if (id->release_sym) {
		RelCall rc = { .d = d, .b = b, .ptr = val };

		rc.sym = id->release_sym;
		rc.ins = ins;
		make_release(&rc);
	}
}

static void make_ident (Destroyer *d, IRBuf *b, Insertion *ins)
{
	Ident *id = d->idents + ins->ident;

	if (ins->pre_only) {
		uint32_t ptr = ins->reg;

		if (id->kind == IDENT_STACK) {
			ptr = new_reg(d->ir, TYPE_i64);
			make_addr_ins(d->ir, b, ptr, ins->reg, d->ir->reg_types[ins->reg]);
		}
		emit_pre_mode(d, b, ins, id, ptr, 0);
		return;
	}
	if (ins->fields_only) {
		make_fields_only_ins(d, b, ins, id);
		return;
	}
	if (ins->dyn_kill) {
		make_dyn_kill(d, b, ins, id);
		return;
	}
	if (id->container) {
		if (type_kind(type_repr(id->cell_type)) == TK_CLASS)
			make_sweep_class(d, b, ins);
		else make_sweep(d, b, ins);
		return;
	}
	if (id->kind == IDENT_STACK)
		make_stack_ident_ins(d, b, ins, id);
	else
		make_heap_ident_ins(d, b, ins, id);
}
typedef struct GlobalInsSpec {
	IR *ir;
	IRBuf *b;
	uint8_t op;
	uint32_t dst;
	uint32_t g;
	TypeId type;
} GlobalInsSpec;

static void make_global_ins (GlobalInsSpec *sp)
{
	IRInstr i = blank(sp->op);

	i.dst = sp->dst;
	i.target = sp->g;
	i.data_type = sp->type;
	buf_push(sp->ir, sp->b, &i, IR_ORIGIN_NONE, NO_REG);
}

typedef struct GlobalSweep {
	Destroyer *d;
	IRBuf *b;
	Insertion *ins;
	Ident *id;
	int class_only;
} GlobalSweep;

static const char *gsweep_release_sym (GlobalSweep *gs)
{
	if (gs->id->release_sym) return gs->id->release_sym;
	if (gs->d->ir->dealloc_fn != NO_REG)
		return gs->d->ir->fns[gs->d->ir->dealloc_fn].sym;
	return "free";
}

static uint32_t gsweep_destroy_sym (GlobalSweep *gs, TypeId t)
{
	TypeId base = type_repr(t);

	if (type_kind(base) == TK_PTR) base = type_repr(types[base].base);
	if (type_kind(base) != TK_CLASS) return NO_SYMBOL;
	return class_destroy_sym(gs->d, base);
}

static uint32_t gsweep_addr_off (GlobalSweep *gs, uint32_t addr, int64_t off)
{
	if (!off) return addr;
	uint32_t c = sweep_const(gs->d, gs->b, off);
	uint32_t sum = new_reg(gs->d->ir, TYPE_i64);
	SweepBinSpec sp = { .d = gs->d, .b = gs->b, .op = IR_ADD,
			.dst = sum, .a = addr, .c = c };
	sweep_bin(&sp);
	return sum;
}

static void gsweep_release_ptr (GlobalSweep *gs, uint32_t val)
{
	RelCall rc = { .d = gs->d, .b = gs->b, .ptr = val };

	rc.sym = gsweep_release_sym(gs);
	rc.ins = gs->ins;
	make_release(&rc);
}

static void gsweep_ptr (GlobalSweep *gs, uint32_t addr, TypeId t)
{
	uint32_t val = new_reg(gs->d->ir, t);
	IRInstr ld_instr = blank(IR_LD_PTR);

	ld_instr.dst = val;
	ld_instr.src1 = addr;
	ld_instr.data_type = t;
	buf_push(gs->d->ir, gs->b, &ld_instr, IR_ORIGIN_NONE, NO_REG);
	uint32_t sym = gsweep_destroy_sym(gs, t);
	if (sym != NO_SYMBOL) {
		TypeId rt = type_repr(t);
		TypeId cls = type_kind(rt) == TK_PTR
				? type_repr(types[rt].base) : TYPE_ERROR;

		if (cls != TYPE_ERROR && class_can_dyn_destroy(gs->d, cls))
			make_destroy_dyn_guarded(gs->d, gs->b, val, cls);
		else make_destroy_guarded(gs->d, gs->b, sym, val);
	}
	gsweep_release_ptr(gs, val);
}

static void make_global_sweep (GlobalSweep *gs, uint32_t addr, TypeId t);

static uint32_t gsweep_elem_addr (GlobalSweep *gs, uint32_t base, uint32_t idx, uint32_t eszr)
{
	uint32_t off = new_reg(gs->d->ir, TYPE_i64);
	SweepBinSpec sp = { .d = gs->d, .b = gs->b, .op = IR_MUL,
			.dst = off, .a = idx, .c = eszr };

	sweep_bin(&sp);
	uint32_t eaddr = new_reg(gs->d->ir, TYPE_i64);
	sp = (SweepBinSpec){ .d = gs->d, .b = gs->b, .op = IR_ADD,
			.dst = eaddr, .a = base, .c = off };
	sweep_bin(&sp);
	return eaddr;
}

static void gsweep_array (GlobalSweep *gs, uint32_t base, TypeId t)
{
	IR *ir = gs->d->ir;
	TypeId leaf = type_flat_element(t);
	uint64_t esz = types[leaf].size;
	uint64_t count = sweep_class_count(t);

	if (!esz || !count) return;
	uint32_t idx = new_reg(ir, TYPE_i64);
	uint32_t cnt = sweep_const(gs->d, gs->b, (int64_t)count);
	uint32_t eszr = sweep_const(gs->d, gs->b, (int64_t)esz);
	uint32_t one = sweep_const(gs->d, gs->b, 1);
	uint32_t ltop = ir->label_count++;
	uint32_t lend = ir->label_count++;
	SweepBinSpec sp = { .d = gs->d, .b = gs->b, .op = IR_MOVE,
			.dst = idx, .a = cnt, .c = NO_REG };

	sweep_bin(&sp);
	sweep_label(gs->d, gs->b, ltop);
	sweep_jump(gs->d, gs->b, IR_JZ, idx, lend);
	sp = (SweepBinSpec){ .d = gs->d, .b = gs->b, .op = IR_SUB,
			.dst = idx, .a = idx, .c = one };
	sweep_bin(&sp);
	make_global_sweep(gs, gsweep_elem_addr(gs, base, idx, eszr), leaf);
	sweep_jump(gs->d, gs->b, IR_JMP, NO_REG, ltop);
	sweep_label(gs->d, gs->b, lend);
}

static uint32_t gsweep_load_word (GlobalSweep *gs, uint32_t addr, int64_t off, TypeId t)
{
	uint32_t val = new_reg(gs->d->ir, t);
	IRInstr ld_instr = blank(IR_LD_PTR);

	ld_instr.dst = val;
	ld_instr.src1 = gsweep_addr_off(gs, addr, off);
	ld_instr.data_type = t;
	buf_push(gs->d->ir, gs->b, &ld_instr, IR_ORIGIN_NONE, NO_REG);
	return val;
}

static void gsweep_slice (GlobalSweep *gs, uint32_t desc, TypeId t)
{
	(void)t;
	uint32_t data = gsweep_load_word(gs, desc, 0, TYPE_i64);
	uint32_t ldone = gs->d->ir->label_count++;

	sweep_jump(gs->d, gs->b, IR_JZ, data, ldone);
	gsweep_release_ptr(gs, data);
	sweep_label(gs->d, gs->b, ldone);
}

static TypeId gsweep_type_at (TypeId t, int64_t off)
{
	TypeId rt = type_repr(t);

	if (type_kind(rt) == TK_STRUCT || type_kind(rt) == TK_CLASS) {
		for (uint16_t f = 0; f < types[rt].field_count; f++) {
			TypeId ft = types[rt].fields[f].type;
			int64_t fo = (int64_t)types[rt].fields[f].offset;

			if (off == fo) return ft;
			if (off > fo && off < fo + (int64_t)types[ft].size)
				return gsweep_type_at(ft, off - fo);
		}
		return TYPE_ERROR;
	}
	if (type_kind(rt) == TK_ARRAY) {
		TypeId base = types[rt].base;
		int64_t esz = (int64_t)types[base].size;

		if (!esz) return TYPE_ERROR;
		if (off % esz == 0) return base;
		return gsweep_type_at(base, off % esz);
	}
	return rt;
}

static int gsweep_has_records (GlobalSweep *gs, uint32_t gi)
{
	Destroyer *d = gs->d;

	for (uint32_t i = 0; i < d->global_elem_count; i++)
		if (d->global_elems[i].global == gi) return 1;
	return 0;
}

static void gsweep_records (GlobalSweep *gs, uint32_t addr, TypeId t)
{
	Destroyer *d = gs->d;
	TypeId rt = type_repr(t);
	uint32_t gi = gs->ins->reg;

	if (type_kind(rt) == TK_SLICE) {
		TypeId leaf = type_flat_element(rt);
		uint32_t data = gsweep_load_word(gs, addr, 0, TYPE_i64);
		uint32_t ldone = d->ir->label_count++;

		sweep_jump(d, gs->b, IR_JZ, data, ldone);
		for (uint32_t i = 0; i < d->global_elem_count; i++)
			if (d->global_elems[i].global == gi)
				make_global_sweep(gs, gsweep_addr_off(gs, data, d->global_elems[i].off), leaf);
		gsweep_release_ptr(gs, data);
		sweep_label(d, gs->b, ldone);
		return;
	}
	for (uint32_t i = 0; i < d->global_elem_count; i++) {
		if (d->global_elems[i].global != gi) continue;
		TypeId leaf = gsweep_type_at(rt, d->global_elems[i].off);

		if (leaf == TYPE_ERROR) continue;
		make_global_sweep(gs, gsweep_addr_off(gs, addr, d->global_elems[i].off), leaf);
	}
}

static void make_global_sweep (GlobalSweep *gs, uint32_t addr, TypeId t)
{
	TypeId rt = type_repr(t);

	if (gs->class_only && type_kind(rt) == TK_PTR)
		return;
	switch (type_kind(rt)) {
	case TK_CLASS:
		make_destroy(gs->d, gs->b, gsweep_destroy_sym(gs, rt), addr);
		for (uint16_t f = 0; f < types[rt].field_count; f++) {
			uint32_t faddr = gsweep_addr_off(gs, addr, (int64_t)types[rt].fields[f].offset);

			make_global_sweep(gs, faddr, types[rt].fields[f].type);
		}
		break;
	case TK_PTR:
		gsweep_ptr(gs, addr, rt);
		break;
	case TK_STRUCT:
		for (uint16_t f = 0; f < types[rt].field_count; f++) {
			uint32_t faddr = gsweep_addr_off(gs, addr, (int64_t)types[rt].fields[f].offset);

			make_global_sweep(gs, faddr, types[rt].fields[f].type);
		}
		break;
	case TK_ARRAY:
		gsweep_array(gs, addr, rt);
		break;
	case TK_SLICE:
		gsweep_slice(gs, addr, rt);
		break;
	default:
		break;
	}
}

static void make_global_agg_ident (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id, TypeId t)
{
	IR *ir = d->ir;
	uint32_t addr = new_reg(ir, TYPE_i64);
	GlobalInsSpec sp = { .ir = ir, .b = b, .op = IR_ADDR_GLOBAL,
			.dst = addr, .g = ins->reg, .type = t };
	GlobalSweep gs = { .d = d, .b = b, .ins = ins, .id = id };

	make_global_ins(&sp);
	if (gsweep_has_records(&gs, ins->reg))
		gsweep_records(&gs, addr, t);
	else {
		gs.class_only = 1;
		make_global_sweep(&gs, addr, t);
	}
}

static void make_global_scalar_ident (Destroyer *d, IRBuf *b, Insertion *ins, Ident *id, TypeId t)
{
	IR *ir = d->ir;
	int use_snap = ins->edge && (ins->snap_owned || ins->snap_inited);
	uint32_t dsym = use_snap ? ins->snap_destroy : id->destroy_sym;
	const char *rsym = use_snap ? ins->snap_release : id->release_sym;

	if (type_kind(t) == TK_CLASS) {
		uint32_t addr = new_reg(ir, TYPE_i64);
		GlobalInsSpec sp = { .ir = ir, .b = b, .op = IR_ADDR_GLOBAL,
				.dst = addr, .g = ins->reg, .type = t };

		make_global_ins(&sp);
		make_destroy(d, b, dsym, addr);
		return;
	}
	uint32_t val = new_reg(ir, t);
	GlobalInsSpec sp = { .ir = ir, .b = b, .op = IR_LD_GLOBAL,
			.dst = val, .g = ins->reg, .type = t };
	make_global_ins(&sp);
	if (use_snap ? (ins->snap_inited && dsym != NO_SYMBOL)
			: (ident_destroy(id)
				|| (ins->edge && id->inited && dsym != NO_SYMBOL)))
		make_global_scalar_destroy(d, b, ins, id, val);
	if (use_snap ? !ins->snap_owned
			: (!ident_owned(id) && !(ins->edge && id->owned)))
		return;
	make_rel_call(d, b, rsym, ins, val);
}

static void make_global_ident (Destroyer *d, IRBuf *b, Insertion *ins)
{
	Ident *id = d->idents + ins->ident;
	IR *ir = d->ir;
	IRGlobal *g = ir->globals + ins->reg;
	TypeId t = g->type;
	TypeKind tk = type_kind(type_repr(t));

	if (tk == TK_STRUCT || tk == TK_ARRAY || tk == TK_SLICE || tk == TK_CLASS) {
		make_global_agg_ident(d, b, ins, id, t);
		return;
	}
	make_global_scalar_ident(d, b, ins, id, t);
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

static uint32_t make_cell_add_off (Destroyer *d, IRBuf *b, uint32_t addr, int64_t off)
{
	IR *ir = d->ir;

	if (!off) return addr;
	uint32_t c = new_reg(ir, TYPE_i64);
	IRInstr ci = blank(IR_CONST);

	ci.dst = c;
	ci.imm64 = off;
	ci.data_type = TYPE_i64;
	buf_push(ir, b, &ci, IR_ORIGIN_NONE, NO_REG);
	uint32_t sum = new_reg(ir, TYPE_i64);
	IRInstr ai = blank(IR_ADD);

	ai.dst = sum;
	ai.src1 = addr;
	ai.src2 = c;
	ai.data_type = TYPE_i64;
	buf_push(ir, b, &ai, IR_ORIGIN_NONE, NO_REG);
	return sum;
}

static uint32_t make_cell_addr (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;

	if (ins->space == 2)
		return make_cell_add_off(d, b, make_space2_base(d, b, ins), ins->off);
	if (ins->space == 1)
		return make_cell_add_off(d, b, ins->reg, ins->off);
	uint32_t addr = new_reg(ir, TYPE_i64);
	make_addr_ins(ir, b, addr, ins->reg, ir->reg_types[ins->reg]);
	return make_cell_add_off(d, b, addr, ins->off);
}

static int defer_body_only_addr (IR *ir, IRDefer *df)
{
	for (uint32_t k = 0; k < df->body_count; k++) {
		IRInstr *in = ir->instrs + df->body_start + k;

		if (in->dst == df->var_reg) return 0;
		if (in->src1 == df->var_reg && in->op != IR_ADDR_LOCAL) return 0;
		if (in->src2 == df->var_reg) return 0;
		if (in->op == IR_SELECT && in->cond == df->var_reg) return 0;
	}
	return 1;
}

static uint32_t make_defer_holder (Destroyer *d, IRBuf *b, Insertion *ins, IRDefer *df, int *is_addr)
{
	*is_addr = 0;
	if (df->cell_target || !ins->cell) return ins->reg;
	if (ins->space == 0 && types[df->var_type].size > 8) return ins->reg;
	if (type_is_aggregate(df->var_type) && defer_body_only_addr(d->ir, df)) {
		*is_addr = 1;
		return make_cell_addr(d, b, ins);
	}
	return make_defer_value(d, b, ins, df);
}

static void make_defer_body_once (Destroyer *d, IRBuf *b, Insertion *ins, IRDefer *df)
{
	IR *ir = d->ir;
	int holder_is_addr = 0;
	uint32_t holder = make_defer_holder(d, b, ins, df, &holder_is_addr);
	CloneSpec cs = { .ir = ir, .b = b, .mode = 2, .var_reg = df->var_reg,
			.holder = holder, .cell_target = df->cell_target,
			.holder_is_addr = holder_is_addr, .origin_from_src = 1 };

	clone_range(&cs, ir->instrs + df->body_start, ir->origins + df->body_start, ir->origin_ids + df->body_start, df->body_count);
}

static uint32_t emit_const_v (Destroyer *d, IRBuf *b, TypeId t, int64_t v)
{
	IRInstr i = blank(IR_CONST);
	uint32_t r = new_reg(d->ir, t);

	i.dst = r;
	i.imm64 = v;
	i.data_type = t;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return r;
}

static uint32_t emit_ld_ptr_v (Destroyer *d, IRBuf *b, uint32_t base,
		int64_t off, TypeId t)
{
	IRInstr i = blank(IR_LD_PTR);
	uint32_t r = new_reg(d->ir, t);

	i.dst = r;
	i.src1 = base;
	i.imm64 = off;
	i.data_type = t;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return r;
}

static void emit_str_ptr_v (Destroyer *d, IRBuf *b, uint32_t base,
		int64_t off, uint32_t val, TypeId t)
{
	IRInstr i = blank(IR_STR_PTR);

	i.src1 = base;
	i.imm64 = off;
	i.src2 = val;
	i.data_type = t;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static void emit_move_v (Destroyer *d, IRBuf *b, uint32_t dst,
		uint32_t src, TypeId t)
{
	IRInstr i = blank(IR_MOVE);

	i.dst = dst;
	i.src1 = src;
	i.data_type = t;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
}

static uint32_t emit_eq_v (Destroyer *d, IRBuf *b, uint32_t a, int64_t v)
{
	uint32_t c = emit_const_v(d, b, TYPE_i64, v);
	IRInstr i = blank(IR_EQ);
	uint32_t r = new_reg(d->ir, TYPE_i64);

	i.dst = r;
	i.src1 = a;
	i.src2 = c;
	i.data_type = TYPE_i64;
	buf_push(d->ir, b, &i, IR_ORIGIN_NONE, NO_REG);
	return r;
}

static uint32_t emit_node_alloc (Destroyer *d, IRBuf *b)
{
	IR *ir = d->ir;
	TypeId pt = type_ptr_to(TYPE_VOID);
	uint32_t sz = emit_const_v(d, b, TYPE_i64, 16);
	uint32_t dst = new_reg(ir, pt);
	IRInstr c = blank(IR_CALL);

	make_arg_ins(ir, b, sz, 0);
	c.dst = dst;
	c.op = IR_CALL;
	c.target = ir_libc_fn(ir, 0);
	c.argc = 1;
	c.data_type = pt;
	buf_push(ir, b, &c, IR_ORIGIN_NONE, NO_REG);
	return dst;
}

static void emit_defer_push (Destroyer *d, IRBuf *b, uint32_t head,
		uint32_t defer_id)
{
	TypeId pt = type_ptr_to(TYPE_VOID);
	uint32_t node = emit_node_alloc(d, b);
	uint32_t idv = emit_const_v(d, b, TYPE_i64, defer_id);

	emit_str_ptr_v(d, b, node, 0, head, pt);
	emit_str_ptr_v(d, b, node, 8, idv, TYPE_i64);
	emit_move_v(d, b, head, node, pt);
}

static void emit_event_free (Destroyer *d, IRBuf *b, uint32_t node)
{
	make_arg_ins(d->ir, b, node, 0);
	make_call_ins(d->ir, b, ir_libc_fn(d->ir, 1), 1);
}

static void emit_defer_dec (Destroyer *d, IRBuf *b, IRDefer *df)
{
	if (df->count_reg == NO_REG) return;
	uint32_t one = sweep_const(d, b, 1);
	uint32_t dec = new_reg(d->ir, TYPE_i64);
	SweepBinSpec sp = { .d = d, .b = b, .op = IR_SUB, .dst = dec,
			.a = df->count_reg, .c = one };

	sweep_bin(&sp);
	emit_move_v(d, b, df->count_reg, dec, TYPE_i64);
}

static void emit_group_dispatch (Destroyer *d, IRBuf *b, uint32_t id_reg,
		uint32_t start, uint32_t count, uint32_t lmatched)
{
	for (uint32_t i = 0; i < count; i++) {
		Insertion *ins = d->inserts + start + i;
		uint32_t gid = ins->defer;
		IRDefer *df = d->ir->defers + gid;
		uint32_t lnext = d->ir->label_count++;
		uint32_t cmp = emit_eq_v(d, b, id_reg, gid);

		sweep_jump(d, b, IR_JZ, cmp, lnext);
		make_defer_body_once(d, b, ins, df);
		emit_defer_dec(d, b, df);
		sweep_jump(d, b, IR_JMP, NO_REG, lmatched);
		sweep_label(d, b, lnext);
	}
}

static void emit_group_reverse (Destroyer *d, IRBuf *b, uint32_t cur,
		uint32_t rev, uint32_t zero, uint32_t lrev, uint32_t lrevdone)
{
	IR *ir = d->ir;
	TypeId pt = type_ptr_to(TYPE_VOID);

	emit_move_v(d, b, rev, zero, pt);
	sweep_label(d, b, lrev);
	sweep_jump(d, b, IR_JZ, cur, lrevdone);
	uint32_t n2 = emit_ld_ptr_v(d, b, cur, 0, pt);
	emit_str_ptr_v(d, b, cur, 0, rev, pt);
	emit_move_v(d, b, rev, cur, pt);
	emit_move_v(d, b, cur, n2, pt);
	sweep_jump(d, b, IR_JMP, NO_REG, lrev);
	sweep_label(d, b, lrevdone);
	(void)ir;
}

static void emit_group_loop (Destroyer *d, IRBuf *b, uint32_t head,
		uint32_t start, uint32_t count)
{
	IR *ir = d->ir;
	TypeId pt = type_ptr_to(TYPE_VOID);
	uint32_t zero = emit_const_v(d, b, pt, 0);
	uint32_t cur = new_reg(ir, pt);
	uint32_t keep = new_reg(ir, pt);
	uint32_t ltop = ir->label_count++;
	uint32_t lmatched = ir->label_count++;
	uint32_t ladv = ir->label_count++;
	uint32_t ldone = ir->label_count++;
	uint32_t lrev = ir->label_count++;
	uint32_t lrevdone = ir->label_count++;

	emit_move_v(d, b, cur, head, pt);
	emit_move_v(d, b, keep, zero, pt);
	sweep_label(d, b, ltop);
	sweep_jump(d, b, IR_JZ, cur, ldone);
	uint32_t next = emit_ld_ptr_v(d, b, cur, 0, pt);
	uint32_t idv = emit_ld_ptr_v(d, b, cur, 8, TYPE_i64);
	emit_group_dispatch(d, b, idv, start, count, lmatched);
	emit_str_ptr_v(d, b, cur, 0, keep, pt);
	emit_move_v(d, b, keep, cur, pt);
	sweep_jump(d, b, IR_JMP, NO_REG, ladv);
	sweep_label(d, b, lmatched);
	emit_event_free(d, b, cur);
	sweep_label(d, b, ladv);
	emit_move_v(d, b, cur, next, pt);
	sweep_jump(d, b, IR_JMP, NO_REG, ltop);
	sweep_label(d, b, ldone);
	emit_move_v(d, b, cur, keep, pt);
	uint32_t rev = new_reg(ir, pt);
	emit_group_reverse(d, b, cur, rev, zero, lrev, lrevdone);
	emit_move_v(d, b, head, rev, pt);
}

static void make_defer_group (Destroyer *d, IRBuf *b, uint32_t f,
		uint32_t start, uint32_t count)
{
	emit_group_loop(d, b, d->defer_heads[f], start, count);
}

static void make_defer_body (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;
	IRDefer *df = ir->defers + ins->defer;

	if (!df->conditional || df->count_reg == NO_REG) {
		make_defer_body_once(d, b, ins, df);
		return;
	}
	uint32_t zero = sweep_const(d, b, 0);
	uint32_t cond = new_reg(ir, TYPE_i64);
	SweepBinSpec sp = { .d = d, .b = b, .op = IR_GT, .dst = cond,
			.a = df->count_reg, .c = zero };
	uint32_t skip = ir->label_count++;
	uint32_t top = ir->label_count++;

	sweep_bin(&sp);
	sweep_jump(d, b, IR_JZ, cond, skip);
	sweep_label(d, b, top);
	make_defer_body_once(d, b, ins, df);
	uint32_t one = sweep_const(d, b, 1);
	uint32_t dec = new_reg(ir, TYPE_i64);
	sp = (SweepBinSpec){ .d = d, .b = b, .op = IR_SUB, .dst = dec,
			.a = df->count_reg, .c = one };
	sweep_bin(&sp);
	IRInstr mv = blank(IR_MOVE);

	mv.dst = df->count_reg;
	mv.src1 = dec;
	mv.data_type = TYPE_i64;
	buf_push(ir, b, &mv, IR_ORIGIN_NONE, NO_REG);
	sweep_jump(d, b, IR_JNZ, df->count_reg, top);
	sweep_label(d, b, skip);
}

typedef struct PointCtx {
	Destroyer *d;
	IRBuf *b;
	uint32_t f;
	uint32_t *pos;
	int *touched;
} PointCtx;

static void alloc_capture_regs (Destroyer *d, IR *ir, uint32_t f)
{
	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *ins = d->inserts + i;

		if (ins->fn != f || !ins->capture) continue;
		if (ins->pre_idx >= d->pre_release_count) continue;
		PreRelease *pr = d->pre_releases + ins->pre_idx;

		if (pr->guard_reg == NO_REG) pr->guard_reg = new_reg(ir, TYPE_i64);
	}
}

static void emit_capture (Destroyer *d, IRBuf *b, Insertion *ins)
{
	if (ins->pre_idx >= d->pre_release_count) return;
	PreRelease *pr = d->pre_releases + ins->pre_idx;

	if (pr->guard_reg == NO_REG) return;
	IR *ir = d->ir;
	IRInstr ld = blank(IR_LD_GLOBAL);

	ld.dst = pr->guard_reg;
	ld.target = ins->arm_global;
	ld.data_type = TYPE_i64;
	buf_push(ir, b, &ld, IR_ORIGIN_NONE, NO_REG);
}

static void emit_arm_write (Destroyer *d, IRBuf *b, Insertion *ins)
{
	IR *ir = d->ir;

	if (ins->arm_idx >= ir->defer_count) return;
	IRDefer *df = ir->defers + ins->arm_idx;

	if (df->arm_global == NO_REG || df->count_reg == NO_REG) return;
	IRInstr st = blank(IR_STR_GLOBAL);

	st.src1 = df->count_reg;
	st.target = df->arm_global;
	st.data_type = TYPE_i64;
	buf_push(ir, b, &st, IR_ORIGIN_NONE, NO_REG);
}

static int defer_uses_stack (Destroyer *d, uint32_t i);

static uint32_t defer_group_count (Destroyer *d, uint32_t pos)
{
	uint32_t count = 0;

	while (pos + count < d->insert_count) {
		Insertion *ins = d->inserts + pos + count;
		Insertion *first = d->inserts + pos;

		if (ins->defer == NO_DEFER || !defer_uses_stack(d, ins->defer)) break;
		if (ins->fn != first->fn || ins->point != first->point
				|| ins->before != first->before) break;
		count++;
	}
	return count;
}

static int point_defer_group (PointCtx *cx, Insertion *ins)
{
	Destroyer *d = cx->d;

	if (ins->defer == NO_DEFER || !defer_uses_stack(d, ins->defer)
			|| d->defer_heads[cx->f] == NO_REG) return 0;
	uint32_t count = defer_group_count(d, *cx->pos);

	make_defer_group(d, cx->b, cx->f, *cx->pos, count);
	*cx->pos += count;
	*cx->touched = 1;
	return 1;
}

static void make_point (PointCtx *cx, uint32_t k, int before)
{
	Destroyer *d = cx->d;

	while (*cx->pos < d->insert_count && d->inserts[*cx->pos].fn == cx->f
			&& d->inserts[*cx->pos].point == k
			&& d->inserts[*cx->pos].before == before) {
		Insertion *ins = d->inserts + *cx->pos;
		Ident *p = d->idents + ins->ident;

		if (point_defer_group(cx, ins)) continue;
		if (ins->capture) {
			emit_capture(d, cx->b, ins);
			*cx->touched = 1;
		} else if (ins->arm_write) {
			emit_arm_write(d, cx->b, ins);
			*cx->touched = 1;
		} else if (ins->defer != NO_DEFER) {
			make_defer_body(d, cx->b, ins);
			*cx->touched = 1;
		} else if (ins->global) {
			make_global_ident(d, cx->b, ins);
			*cx->touched = 1;
		} else if (ident_owned(p) || ident_destroy(p) || ident_pointee(p)
				|| p->pre_release >= 0 || ins->dyn_kill || ins->fields_only
				|| ins->pre_only || ins->edge || ins->skip_destroy || ins->guard) {
			uint32_t skip = NO_LABEL;

			if (ins->guard) {
				LoopGuard *g = d->loop_guards + ins->guard - 1;

				skip = d->ir->label_count++;
				sweep_jump(d, cx->b, IR_JZ, g->reg, skip);
			}
			make_ident(d, cx->b, ins);
			if (skip != NO_LABEL) sweep_label(d, cx->b, skip);
			*cx->touched = 1;
		}
		(*cx->pos)++;
	}
}

static int defer_uses_stack (Destroyer *d, uint32_t i)
{
	return d->defer_stack_used && i < d->ir->defer_count
			&& d->defer_stack_used[i];
}

static void emit_defer_head_init (Destroyer *d, IRBuf *b, uint32_t f)
{
	uint32_t found = NO_REG;

	for (uint32_t i = 0; i < d->ir->defer_count; i++)
		if (defer_uses_stack(d, i) && d->ir->defers[i].fn == f) {
			found = i;
			break;
		}
	if (found == NO_REG) return;
	if (d->defer_heads[f] == NO_REG)
		d->defer_heads[f] = new_reg(d->ir, type_ptr_to(TYPE_VOID));
	emit_move_v(d, b, d->defer_heads[f],
			emit_const_v(d, b, type_ptr_to(TYPE_VOID), 0),
			type_ptr_to(TYPE_VOID));
}

static void emit_defer_inits (Destroyer *d, IRBuf *b, uint32_t f)
{
	IR *ir = d->ir;

	emit_defer_head_init(d, b, f);
	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (df->fn != f || !df->smart || !df->conditional) continue;
		if (df->count_reg == NO_REG) df->count_reg = new_reg(ir, TYPE_i64);
		emit_move_v(d, b, df->count_reg,
				emit_const_v(d, b, TYPE_i64, 0), TYPE_i64);
	}
}

static void emit_defer_incs (Destroyer *d, IRBuf *b, uint32_t f, uint32_t start, uint32_t k)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (df->fn != f || !df->smart || !df->conditional) continue;
		if (df->body_start <= start || df->body_start - 1u - start != k) continue;
		uint32_t one = sweep_const(d, b, 1);
		uint32_t sum = new_reg(ir, TYPE_i64);
		SweepBinSpec sp = { .d = d, .b = b, .op = IR_ADD, .dst = sum,
				.a = df->count_reg, .c = one };

		sweep_bin(&sp);
		IRInstr mv = blank(IR_MOVE);

		mv.dst = df->count_reg;
		mv.src1 = sum;
		mv.data_type = TYPE_i64;
		buf_push(ir, b, &mv, IR_ORIGIN_NONE, NO_REG);
		if (defer_uses_stack(d, i) && d->defer_heads[f] != NO_REG)
			emit_defer_push(d, b, d->defer_heads[f], i);
	}
}

static uint32_t next_defer_inc (Destroyer *d, uint32_t f, uint32_t start, uint32_t k)
{
	IR *ir = d->ir;
	uint32_t best = NO_REG;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (df->fn != f || !df->smart || !df->conditional) continue;
		uint32_t rk = df->body_start <= start ? NO_REG : df->body_start - 1u - start;

		if (rk == NO_REG || rk <= k) continue;
		if (best == NO_REG || rk < best) best = rk;
	}
	return best;
}

static void emit_guard_inits (Destroyer *d, IRBuf *b, uint32_t f)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < d->loop_guard_count; i++) {
		LoopGuard *g = d->loop_guards + i;

		if (g->fn != f) continue;
		if (g->reg == NO_REG) g->reg = new_reg(ir, TYPE_i64);
		IRInstr c = blank(IR_CONST);

		c.dst = g->reg;
		c.imm64 = 0;
		c.data_type = TYPE_i64;
		buf_push(ir, b, &c, IR_ORIGIN_NONE, NO_REG);
	}
}

static void emit_guard_sets (Destroyer *d, IRBuf *b, uint32_t f, uint32_t k)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < d->loop_guard_count; i++) {
		LoopGuard *g = d->loop_guards + i;

		if (g->fn != f || g->set_k + 1 != k || g->reg == NO_REG) continue;
		IRInstr c = blank(IR_CONST);

		c.dst = g->reg;
		c.imm64 = 1;
		c.data_type = TYPE_i64;
		buf_push(ir, b, &c, IR_ORIGIN_NONE, NO_REG);
	}
}

static uint32_t next_guard_set (Destroyer *d, uint32_t f, uint32_t k)
{
	uint32_t best = NO_REG;

	for (uint32_t i = 0; i < d->loop_guard_count; i++) {
		LoopGuard *g = d->loop_guards + i;

		if (g->fn != f || g->set_k + 1 <= k) continue;
		if (best == NO_REG || g->set_k + 1 < best) best = g->set_k + 1;
	}
	return best;
}

static void rebuild_set_regs (IR *ir, IRFn *fn)
{
	ir->reg_types = fn->reg_types;
	ir->reg_type_cap = fn->reg_cap;
	ir->addressed = fn->addressed;
	ir->addressed_cap = fn->addressed_cap;
	ir->reg_count = fn->reg_count;
}

static void rebuild_finish (IR *ir, IRFn *fn, IRBuf *b, int touched)
{
	fn->count = b->count - fn->start;
	fn->reg_count = ir->reg_count;
	fn->reg_cap = ir->reg_type_cap;
	fn->reg_types = ir->reg_types;
	fn->addressed = ir->addressed;
	fn->addressed_cap = ir->addressed_cap;
	if (touched) fn->no_tail = 1;
}

static void rebuild_push_range (PointCtx *pc, uint32_t start, uint32_t k, uint32_t end)
{
	IR *ir = pc->d->ir;
	RangeSpec rs = { .in = ir->instrs + start + k, .origins = ir->origins + start + k, .ids = ir->origin_ids + start + k, .n = end - k };

	buf_push_range(ir, pc->b, &rs);
}

static void rebuild_fn (Destroyer *d, IRBuf *b, uint32_t f, uint32_t *pos)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + f;
	uint32_t start = fn->start;
	uint32_t count = fn->count;
	int touched = 0;

	rebuild_set_regs(ir, fn);
	alloc_capture_regs(d, ir, f);
	fn->start = b->count;
	emit_guard_inits(d, b, f);
	emit_defer_inits(d, b, f);
	PointCtx pc = { .d = d, .b = b, .f = f, .pos = pos, .touched = &touched };
	uint32_t k = 0;

	while (k < count) {
		uint32_t end = count;

		emit_defer_incs(d, b, f, start, k);
		emit_guard_sets(d, b, f, k);
		make_point(&pc, k, 1);
		if (*pos < d->insert_count && d->inserts[*pos].fn == f)
			end = d->inserts[*pos].point;
		uint32_t ni = next_defer_inc(d, f, start, k);
		uint32_t ng = next_guard_set(d, f, k);

		if (ni != NO_REG && (end == count || ni < end)) end = ni;
		if (ng != NO_REG && (end == count || ng < end)) end = ng;
		if (end <= k) end = k + 1;
		if (end > count) end = count;
		rebuild_push_range(&pc, start, k, end);
		k = end;
		make_point(&pc, k - 1, 0);
	}
	emit_guard_sets(d, b, f, count);
	make_point(&pc, count, 1);
	rebuild_finish(ir, fn, b, touched);
}

static void setup_defer_stacks (Destroyer *d)
{
	IR *ir = d->ir;
	uint32_t any = 0;

	if (!ir->defer_count) return;
	d->defer_stack_used = arena_alloc(ir->arena, ir->defer_count);
	memset(d->defer_stack_used, 0, ir->defer_count);
	for (uint32_t i = 0; i < d->insert_count; i++) {
		Insertion *ins = d->inserts + i;
		IRDefer *df;

		if (ins->defer == NO_DEFER || ins->defer >= ir->defer_count) continue;
		df = ir->defers + ins->defer;
		if (!df->smart || !df->conditional || df->fn != ins->fn) continue;
		if (!d->defer_stack_used[ins->defer]) {
			d->defer_stack_used[ins->defer] = 1;
			any = 1;
		}
	}
	if (!any) {
		d->defer_stack_used = NULL;
		return;
	}
	ir_libc_fn(ir, 0);
	ir_libc_fn(ir, 1);
	d->defer_heads = arena_alloc(ir->arena, sizeof(uint32_t) * ir->fn_count);
	for (uint32_t f = 0; f < ir->fn_count; f++) d->defer_heads[f] = NO_REG;
}

void insert_destroyers (Destroyer *d)
{
	IR *ir = d->ir;

	if (!d->insert_count) return;
	setup_defer_stacks(d);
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
