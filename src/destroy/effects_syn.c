#include <stdio.h>
#include "destroy/destroy.h"
#include "destroy/effects_internal.h"
#include "ir/internal.h"
#include "sema/common.h"

#include <string.h>

const char *defer_release_name (Destroyer *d, uint32_t idx)
{
	IRDefer *df = d->ir->defers + idx;

	if (df->direct_release) return df->direct_release;
	if (df->syn_fn != NO_REG) return d->ir->fns[df->syn_fn].sym;
	return NULL;
}

char *defer_syn_name (Destroyer *d, uint32_t idx, IRDefer *df)
{
	IR *ir = d->ir;
	IRFn *src = ir->fns + df->fn;
	const char *mod = ir->mod ? ir->mod : "m";
	const char *fmt = "_r2_d_%s_%u%.*s_%u%.*s_%u";
	int n = snprintf(NULL, 0, fmt, mod, (unsigned)src->len,
			(int)src->len, src->name, (unsigned)df->var_len,
			(int)df->var_len, df->var_name, (unsigned)idx);
	char *name = arena_alloc(ir->arena, (size_t)n + 1);

	snprintf(name, (size_t)n + 1, fmt, mod, (unsigned)src->len,
			(int)src->len, src->name, (unsigned)df->var_len,
			(int)df->var_len, df->var_name, (unsigned)idx);
	return name;
}

static TypeId syn_word_type (TypeId t, uint32_t i)
{
	TypeKind k = type_kind(type_repr(t));

	if ((k == TK_STRUCT || k == TK_CLASS) && struct_eightbytes(t)) return TYPE_u64;
	if (type_dyn_rank(t) > 0) return i == 0 ? type_ptr_to(type_flat_element(t)) : TYPE_i64;
	if (k == TK_STRUCT) return type_ptr_to(t);
	if (k == TK_ARRAY) return type_ptr_to(type_flat_element(t));
	return t;
}

static int syn_slot_style (IR *ir, IRDefer *df)
{
	for (uint32_t k = 0; k < df->body_count; k++) {
		IRInstr *in = ir->instrs + df->body_start + k;

		if (in->op == IR_ADDR_LOCAL && in->src1 == df->var_reg) return 1;
	}
	return 0;
}

static uint32_t syn_emit_slot_params (Destroyer *d, IRDefer *df, uint32_t *pregs, uint32_t words)
{
	IR *ir = d->ir;
	uint32_t slot = new_reg(ir, df->var_type);
	uint32_t addr = new_reg(ir, TYPE_i64);
	TypeId wt0 = syn_word_type(df->var_type, 0);

	make_addr_local(ir, addr, slot, df->var_type);
	if (words == 1 && type_kind(type_repr(wt0)) == TK_PTR && type_is_aggregate(df->var_type)) {
		gen_copy(ir, addr, pregs[0], df->var_type);
		return slot;
	}
	uint64_t off = 0;

	for (uint32_t i = 0; i < words; i++) {
		make_str_ptr(ir, add_offset(ir, addr, off), pregs[i], syn_word_type(df->var_type, i));
		off += 8;
	}
	return slot;
}

static uint32_t syn_emit_params (Destroyer *d, IRDefer *df, IRFn *src, int32_t *map, uint32_t src_regs)
{
	IR *ir = d->ir;
	uint32_t words = struct_eightbytes(df->var_type) ? struct_eightbytes(df->var_type)
			: 1u + (uint32_t)type_dyn_rank(df->var_type);
	uint32_t *pregs = arena_alloc(ir->arena, sizeof(uint32_t) * (words ? words : 1));

	for (uint32_t i = 0; i < words; i++) {
		IRInstr in = {0};

		pregs[i] = new_reg(ir, syn_word_type(df->var_type, i));
		in.op = IR_PARAM;
		in.dst = pregs[i];
		in.src1 = NO_REG;
		in.src2 = NO_REG;
		in.target = i;
		in.data_type = syn_word_type(df->var_type, i);
		push_instr_origin(ir, &in, IR_ORIGIN_NONE, NO_REG);
	}
	if (syn_slot_style(ir, df)) return syn_emit_slot_params(d, df, pregs, words);
	uint32_t pos = NO_REG;
	uint32_t pi = 0;

	for (uint32_t at = src->start; at < src->start + src->count && ir->instrs[at].op == IR_PARAM; at++) {
		if (ir->instrs[at].dst == df->var_reg) pos = pi;
		if (pos != NO_REG && pi - pos < words && ir->instrs[at].dst < src_regs)
			map[ir->instrs[at].dst] = (int32_t)pregs[pi - pos];
		pi++;
	}
	return pregs[0];
}

static void syn_mark_addressed (IR *ir, uint8_t *src_addr, int32_t *map,
		uint32_t src_regs)
{
	if (!ir->addressed || !src_addr) return;
	for (uint32_t r = 0; r < src_regs; r++)
		if (map[r] >= 0 && src_addr[r] && (uint32_t)map[r] < ir->addressed_cap)
			ir->addressed[map[r]] = 1;
}

static void syn_copy_body (SynCopySpec *sp)
{
	IR *ir = sp->d->ir;
	IRDefer *df = sp->df;

	if (df->var_reg < sp->src_regs && sp->map[df->var_reg] < 0)
		sp->map[df->var_reg] = (int32_t)sp->param;
	CloneSpec cs = { .ir = ir, .mode = 1, .regmap = sp->map,
			.regmap_count = sp->src_regs, .regtypes = sp->src_types,
			.origin_from_src = 1, .append_ir = 1 };

	clone_range(&cs, ir->instrs + df->body_start,
			ir->origins + df->body_start,
			ir->origin_ids + df->body_start, df->body_count);
	syn_mark_addressed(ir, sp->src_addr, sp->map, sp->src_regs);
}

static uint32_t syn_setup_fn (IR *ir, IRDefer *df, char *name)
{
	IRFn fn = {0};

	fn.name = name;
	fn.sym = name;
	fn.len = (uint16_t)strlen(name);
	fn.ret_type = TYPE_VOID;
	fn.param_count = struct_eightbytes(df->var_type) ? struct_eightbytes(df->var_type)
			: 1u + (uint32_t)type_dyn_rank(df->var_type);
	fn.is_pub = ir->fns[df->fn].is_pub;
	fn.is_syn = 1;
	fn.no_tail = 1;
	fn.decl = NO_NODE;
	fn.destroy_sym = NO_SYMBOL;
	fn.sret = NO_REG;
	uint32_t fidx = push_fn(ir, &fn);

	ir->reg_count = 0;
	ir->reg_types = NULL;
	ir->reg_type_cap = 0;
	ir->addressed = NULL;
	ir->addressed_cap = 0;
	ir->no_tail = 0;
	ir->temp_count = 0;
	ir->loop_count = 0;
	ir->defer_depth = 0;
	ir->cur_fn = fidx;
	ir->sret = NO_REG;
	ir->desc_epoch++;
	ir->cur_line = df->line;
	ir->cur_col = df->col;
	ir->fns[fidx].start = ir->instr_count;
	return fidx;
}

static void syn_finish_fn (IR *ir, uint32_t idx, uint32_t fidx)
{
	IRInstr ri = {0};
	IRFn *nf = ir->fns + fidx;

	ri.op = IR_RET;
	ri.dst = NO_REG;
	ri.src1 = NO_REG;
	ri.src2 = NO_REG;
	ri.data_type = TYPE_VOID;
	push_instr_origin(ir, &ri, IR_ORIGIN_NONE, NO_REG);
	nf->count = ir->instr_count - nf->start;
	nf->reg_count = ir->reg_count;
	nf->reg_cap = ir->reg_type_cap;
	nf->addressed_cap = ir->addressed_cap;
	nf->reg_types = ir->reg_types;
	nf->addressed = ir->addressed;
	ir->defers[idx].syn_fn = fidx;
}

typedef struct SynAppendSpec {
	Destroyer *d;
	IRDefer *df;
	uint32_t *pregs;
	uint32_t param;
	uint32_t words;
	int slot_style;
} SynAppendSpec;

static int syn_release_guarded (IR *ir, uint32_t fn)
{
	const char *sym = ir->fns[fn].sym;

	return !sym || strcmp(sym, "free") != 0;
}

static void syn_call_destroy (Destroyer *d, TypeId cls, uint32_t ptr)
{
	IR *ir = d->ir;
	uint32_t sym = class_destroy_sym(d, cls);

	if (sym == NO_SYMBOL) return;
	uint32_t fn = ir->symtab->symbols[sym].ir_id;
	if (fn == NO_REG || fn >= ir->fn_count) return;
	if (destroy_has_self(ir, sym)) {
		make_arg(ir, ptr, 0);
		make_call(ir, fn, 1, TYPE_VOID);
	} else make_call(ir, fn, 0, TYPE_VOID);
}

static void syn_append_ptr (SynAppendSpec *sp, TypeId t)
{
	IR *ir = sp->d->ir;
	IRDefer *df = sp->df;
	TypeId base = type_repr(types[t].base);
	uint32_t relfn = ir->dealloc_fn != NO_REG ? ir->dealloc_fn : ir_libc_fn(ir, 1);
	int want_destroy = type_kind(t) == TK_PTR
		&& type_kind(base) == TK_CLASS && !df->body_drops
		&& class_destroy_sym(sp->d, base) != NO_SYMBOL;

	if (want_destroy) {
		uint32_t skip = ir->label_count++;

		make_jump(ir, IR_JZ, sp->pregs[0], skip);
		syn_call_destroy(sp->d, base, sp->pregs[0]);
		make_arg(ir, sp->pregs[0], 0);
		make_call(ir, relfn, 1, TYPE_VOID);
		make_label(ir, skip);
		return;
	}
	if (syn_release_guarded(ir, relfn)) {
		uint32_t skip = ir->label_count++;

		make_jump(ir, IR_JZ, sp->pregs[0], skip);
		make_arg(ir, sp->pregs[0], 0);
		make_call(ir, relfn, 1, TYPE_VOID);
		make_label(ir, skip);
		return;
	}
	make_arg(ir, sp->pregs[0], 0);
	make_call(ir, relfn, 1, TYPE_VOID);
}

static void syn_materialize_words (SynAppendSpec *sp, uint32_t addr)
{
	IR *ir = sp->d->ir;
	uint64_t off = 0;

	for (uint32_t i = 0; i < sp->words; i++) {
		make_str_ptr(ir, add_offset(ir, addr, off), sp->pregs[i],
				syn_word_type(sp->df->var_type, i));
		off += 8;
	}
}

static void syn_append_class (SynAppendSpec *sp)
{
	IR *ir = sp->d->ir;
	uint32_t addr = new_reg(ir, TYPE_i64);

	if (sp->slot_style) {
		make_addr_local(ir, addr, sp->param, sp->df->var_type);
	} else {
		uint32_t slot = new_reg(ir, sp->df->var_type);

		make_addr_local(ir, addr, slot, sp->df->var_type);
		syn_materialize_words(sp, addr);
	}
	if (!sp->df->body_drops)
		syn_call_destroy(sp->d, type_repr(sp->df->var_type), addr);
}

static void syn_append_release (SynAppendSpec *sp)
{
	IRDefer *df = sp->df;
	TypeId t = type_repr(df->var_type);
	TypeKind kind = type_kind(t);

	if (df->body_releases || df->body_escapes) return;
	if (kind == TK_PTR || kind == TK_SLICE) {
		if (df->ret_owned_seen && !df->ret_borrowed_seen)
			syn_append_ptr(sp, t);
	} else if (kind == TK_CLASS) syn_append_class(sp);
}

static uint32_t create_syn_fn (Destroyer *d, uint32_t idx)
{
	IR *ir = d->ir;
	IRDefer *df = ir->defers + idx;
	IRFn *src = ir->fns + df->fn;
	uint32_t src_regs = src->reg_count;
	TypeId *src_types = src->reg_types;
	uint8_t *src_addr = src->addressed;
	char *name = defer_syn_name(d, idx, df);
	int32_t *map = arena_alloc(ir->arena, sizeof(int32_t) * (src_regs ? src_regs : 1));

	for (uint32_t i = 0; i < src_regs; i++) map[i] = -1;
	uint32_t fidx = syn_setup_fn(ir, df, name);
	uint32_t param = syn_emit_params(d, df, ir->fns + df->fn, map, src_regs);

	SynCopySpec sp = { .d = d, .df = df, .src_regs = src_regs,
			.src_types = src_types, .src_addr = src_addr, .map = map,
			.param = param };

	syn_copy_body(&sp);
	uint32_t words = struct_eightbytes(df->var_type)
		? struct_eightbytes(df->var_type)
		: 1u + (uint32_t)type_dyn_rank(df->var_type);
	uint32_t *pregs = arena_alloc(ir->arena,
			sizeof(uint32_t) * (words ? words : 1));
	uint32_t np = 0;

	for (uint32_t at = ir->fns[fidx].start;
			at < ir->instr_count && ir->instrs[at].op == IR_PARAM; at++)
		if (np < words) pregs[np++] = ir->instrs[at].dst;
	SynAppendSpec asp = { .d = d, .df = df, .pregs = pregs, .param = param,
			.words = words, .slot_style = syn_slot_style(ir, df) };

	syn_append_release(&asp);
	syn_finish_fn(ir, idx, fidx);
	return fidx;
}

int create_syn_defers (Destroyer *d)
{
	IR *ir = d->ir;
	int created = 0;

	if (d->defer_mode == DESTROY_BLOCK) return 0;
	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!df->smart || !df->returns_value || df->direct_release) continue;
		if (df->syn_fn != NO_REG) continue;
		IRFn *fn = ir->fns + df->fn;

		if (fn->ret_annot && df->ret_slot < (fn->ret_count > 1 ? fn->ret_count : 1)
				&& fn->ret_annot[df->ret_slot])
			continue;
		create_syn_fn(d, i);
		created = 1;
	}
	return created;
}

