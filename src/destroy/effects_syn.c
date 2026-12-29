#include <stdio.h>
#include "destroy/destroy.h"
#include "destroy/analysis.h"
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
	int n = snprintf(NULL, 0, fmt, mod, (unsigned)src->len, (int)src->len, src->name, (unsigned)df->var_len, (int)df->var_len, df->var_name, (unsigned)idx);
	char *name = arena_alloc(ir->arena, (size_t)n + 1);

	snprintf(name, (size_t)n + 1, fmt, mod, (unsigned)src->len, (int)src->len, src->name, (unsigned)df->var_len, (int)df->var_len, df->var_name, (unsigned)idx);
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

static void syn_mark_addressed (IR *ir, uint8_t *src_addr, int32_t *map, uint32_t src_regs)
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

	clone_range(&cs, ir->instrs + df->body_start, ir->origins + df->body_start, ir->origin_ids + df->body_start, df->body_count);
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

static uint32_t create_syn_fn (Destroyer *d, uint32_t idx, const uint32_t *members, uint32_t n_members)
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

	for (uint32_t m = n_members; m > 0; m--) {
		uint32_t mi = members[m - 1];
		IRDefer *mf = ir->defers + mi;
		SynCopySpec sp = { .d = d, .df = mf, .src_regs = src_regs,
				.src_types = src_types, .src_addr = src_addr, .map = map,
				.param = param };

		if (mf->var_reg != df->var_reg && mf->var_reg < src_regs)
			map[mf->var_reg] = (int32_t)param;
		syn_copy_body(&sp);
	}
	syn_finish_fn(ir, idx, fidx);
	return fidx;
}

static const char *copy_syn_name (Destroyer *d, uint32_t idx)
{
	IRDefer *df = d->ir->defers + idx;
	char *raw = defer_syn_name(d, idx, df);
	size_t len = strlen(raw);
	char *copy = arena_alloc(d->root_arena, len + 1);

	memcpy(copy, raw, len + 1);
	return copy;
}

static const char *defer_arm_name (Destroyer *d, uint32_t idx)
{
	const char *base = copy_syn_name(d, idx);
	size_t len = strlen(base);
	char *name = arena_alloc(d->root_arena, len + 5);

	memcpy(name, base, len);
	memcpy(name + len, "_arm", 5);
	return name;
}

static void build_pre_defers (Destroyer *d, uint32_t f)
{
	IR *ir = d->ir;
	IRFn *fn = ir->fns + f;
	uint32_t n = 0;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (df->fn == f && df->smart && df->returns_value && df->new_pre)
			n++;
	}
	fn->pre_defer_count = n;
	fn->pre_defers = NULL;
	if (!n) return;
	IRPreDefer *arr = arena_alloc(d->root_arena, sizeof(IRPreDefer) * n);
	uint32_t ret_n = fn_ret_count(ir, fn);

	if (!ret_n) ret_n = 1;
	uint32_t k = 0;

	for (uint32_t slot = 0; slot < ret_n; slot++) {
		for (uint32_t j = ir->defer_count; j > 0; j--) {
			uint32_t idx = j - 1;
			IRDefer *df = ir->defers + idx;

			if (df->fn != f || !df->smart || !df->returns_value
					|| !df->new_pre || df->ret_slot != slot)
				continue;
			arr[k].sym = df->direct_release ? df->direct_release
					: copy_syn_name(d, idx);
			arr[k].arm_global = df->arm_global;
			arr[k].slot = (uint8_t)slot;
			arr[k].releases = (uint8_t)(df->direct_release != NULL || df->body_releases || df->body_drops);
			k++;
		}
	}
	fn->pre_defers = arr;
}

static void create_arm_globals (Destroyer *d)
{
	IR *ir = d->ir;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!df->new_pre || df->arm_global != NO_REG) continue;
		df->arm_global = ir_declare_scratch_global(ir, defer_arm_name(d, i));
	}
}

static int create_new_pre_fns (Destroyer *d)
{
	IR *ir = d->ir;
	int created = 0;

	for (uint32_t i = 0; i < ir->defer_count; i++) {
		IRDefer *df = ir->defers + i;

		if (!df->smart || !df->returns_value || !df->new_pre
				|| df->direct_release || df->syn_fn != NO_REG)
			continue;
		uint32_t members[1] = { i };

		create_syn_fn(d, i, members, 1);
		created = 1;
	}
	return created;
}

static int create_legacy_pre_fn (Destroyer *d, uint32_t i)
{
	IR *ir = d->ir;
	IRDefer *df = ir->defers + i;
	IRFn *fn = ir->fns + df->fn;

	if (!df->smart || !df->returns_value || df->direct_release
			|| df->early_exec || df->new_pre || df->syn_fn != NO_REG)
		return 0;
	if (fn->ret_annot && df->ret_slot < (fn->ret_count > 1 ? fn->ret_count : 1)
			&& fn->ret_annot[df->ret_slot])
		return 0;
	uint32_t *members = arena_alloc(ir->arena, sizeof(uint32_t) * (ir->defer_count - i));
	uint32_t n_members = 0;

	for (uint32_t j = i; j < ir->defer_count; j++) {
		IRDefer *mj = ir->defers + j;

		if (!mj->smart || !mj->returns_value || mj->direct_release
				|| mj->early_exec || mj->new_pre || mj->syn_fn != NO_REG)
			continue;
		if (mj->fn != df->fn || mj->ret_slot != df->ret_slot
				|| mj->var_reg != df->var_reg
				|| mj->var_type != df->var_type)
			continue;
		members[n_members++] = j;
	}
	uint32_t fidx = create_syn_fn(d, i, members, n_members);

	for (uint32_t k = 0; k < n_members; k++)
		ir->defers[members[k]].syn_fn = fidx;
	return 1;
}

int create_syn_defers (Destroyer *d)
{
	IR *ir = d->ir;
	int created = 0;

	if (d->defer_mode == DESTROY_BLOCK) return 0;
	create_arm_globals(d);
	created |= create_new_pre_fns(d);
	for (uint32_t i = 0; i < ir->defer_count; i++)
		created |= create_legacy_pre_fn(d, i);
	for (uint32_t f = 0; f < ir->fn_count; f++)
		build_pre_defers(d, f);
	return created;
}

