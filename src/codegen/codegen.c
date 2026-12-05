#include "codegen/codegen.h"
#include "codegen/dwarf.h"
#include "codegen/x86-64/x86_64.h"
#include "util/strbuf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>

int cg_verify_regalloc;

#define CG_BUF_INIT (8u << 10)

typedef struct Backend {
	const char *name;
	const char *target;
	int (*generate) (CodeGen *c);
} Backend;

static const Backend backends[ARCH_COUNT] = {
	[ARCH_X86_64] = { "x86-64", "x86-64-sysv", gen_x86_64 },
	[ARCH_ARM] = { "ARM", "arm-aapcs", NULL },
	[ARCH_RISCV] = { "RISC-V", "riscv64-lp64", NULL },
	[ARCH_INTERP] = { "interpreter", "interpreter", NULL }
};

int init_codegen (CodeGen *c, Arch arch, IR *ir, const char *out, OptLevel level)
{
	const Backend *b = backends + arch;

	if (!b->generate) {
		fprintf(stderr, "Error: %s backend is not implemented\n", b->name);
		return 1;
	}
	c->ir = ir;
	c->out = out;
	c->target = b->target;
	c->opt_level = level;
	c->generate = b->generate;
	c->len = 0;
	c->cap = CG_BUF_INIT;
	c->code = malloc(c->cap);
	if (!c->code) {
		fprintf(stderr, "Not enough memory\n");
		exit(1);
	}
	return 0;
}

static int write_output (CodeGen *c)
{
	int to_stdout = strcmp(c->out, "-") == 0;
	FILE *f = to_stdout ? stdout : fopen(c->out, "wb");
	int failed = 0;

	if (!f) {
		fprintf(stderr, "Error: could not open %s for writing: %s\n",
				c->out, strerror(errno));
		return 1;
	}
	if (fwrite(c->code, 1, c->len, f) != c->len) failed = 1;
	if (to_stdout && fflush(f) != 0) failed = 1;
	if (!to_stdout && fclose(f) != 0) failed = 1;

	if (failed) {
		fprintf(stderr, "Error: could not write %s\n", c->out);
		if (!to_stdout) remove(c->out);
	}
	return failed;
}

static void mark_written_globals (IR *ir)
{
	for (uint32_t g = 0; g < ir->global_count; g++)
		if (ir->globals[g].is_extern) ir->globals[g].written = 1;

	for (uint32_t f = 0; f < ir->fn_count; f++) {
		IRFn *fn = ir->fns + f;

		if (f == ir->init_fn) continue;
		for (uint32_t j = 0; j < fn->count; j++) {
			IRInstr *in = ir->instrs + fn->start + j;

			if (in->op == IR_STR_GLOBAL) ir->globals[in->target].written = 1;
			if (in->op == IR_ADDR_GLOBAL) ir->globals[in->target].written = 1;
		}
	}
}

static const uint8_t taint_flows[IR_COUNT] =
{
	[IR_MOVE] = 1, [IR_EXTEND] = 1, [IR_SELECT] = 1,
	[IR_ADD] = 1, [IR_SUB] = 1, [IR_MUL] = 1, [IR_DIV] = 1, [IR_MOD] = 1,
	[IR_AND_A] = 1, [IR_OR_A] = 1, [IR_XOR] = 1,
	[IR_RS] = 1, [IR_LS] = 1, [IR_NEG] = 1, [IR_NOT_A] = 1
};

static int taint_step (IR *ir, IRFn *fn, uint8_t *taint)
{
	int changed = 0;

	for (uint32_t i = 0; i < fn->count; i++) {
		IRInstr *in = ir->instrs + fn->start + i;
		int src = (in->src1 != NO_REG && taint[in->src1])
				|| (in->src2 != NO_REG && taint[in->src2]);

		if (in->dst == NO_REG || taint[in->dst]) continue;
		if (in->op != IR_ADDR_LOCAL && !(taint_flows[in->op] && src)) continue;
		taint[in->dst] = 1;
		changed = 1;
	}
	return changed;
}

static int frame_escapes (IR *ir, IRFn *fn, const uint8_t *taint)
{
	for (uint32_t i = 0; i < fn->count; i++) {
		IRInstr *in = ir->instrs + fn->start + i;

		if (in->dst != NO_REG && taint[in->dst] && reg_addressed(fn, in->dst)) return 1;
		if (in->op == IR_ARG && taint[in->src1]) return 1;
		if ((in->op == IR_STR_PTR || in->op == IR_STR_LOCAL) && taint[in->src2]) return 1;
		if (in->op == IR_STR_GLOBAL && taint[in->src1]) return 1;
	}
	return 0;
}

static void mark_tail_frames (CodeGen *c)
{
	IR *ir = c->ir;

	for (uint32_t i = 0; i < ir->fn_count; i++) {
		IRFn *fn = ir->fns + i;
		size_t bytes = (size_t)fn->reg_count + 1;

		if (fn->is_extern || !fn->count) continue;
		ArenaMark mark = arena_mark(c->arena);
		uint8_t *taint = arena_alloc(c->arena, bytes);
		memset(taint, 0, bytes);
		while (taint_step(ir, fn, taint))
			;
		fn->no_tail |= (uint8_t)frame_escapes(ir, fn, taint);
		arena_release(c->arena, &mark);
	}
}

int codegen_run (CodeGen *c)
{
	if (c->dwarf) dwarf_init(c);
	mark_written_globals(c->ir);
	mark_tail_frames(c);
	int failed = c->generate(c) || write_output(c);
	free(c->code);
	c->code = NULL;
	return failed;
}

void cg_printf (CodeGen *c, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	sb_vprintf(&c->code, &c->len, &c->cap, fmt, ap);
	va_end(ap);
}


static int call_has_float_args (IR *ir, IRFn *fn, IRInstr *call)
{
	IRInstr *first = call;

	while (first > ir->instrs + fn->start && (first - 1)->op == IR_ARG)
		first--;
	for (IRInstr *a = first; a < call; a++)
		if (type_is_float(fn->reg_types[a->src1])) return 1;
	return 0;
}

int cg_is_tail_call (IR *ir, IRFn *fn, Reg *regs, RegCtx *ctx, IRInstr *call)
{
	if (fn->no_tail || call->op != IR_CALL) return 0;

	uint32_t max_args = ctx->arch->arg_reg_max;
	IRInstr *end = ir->instrs + fn->start + fn->count;
	IRInstr *ret = call + 1;
	uint32_t at = (uint32_t)(call - (ir->instrs + fn->start));
	TypeId from = ir->fns[call->target].ret_type;
	TypeId to = fn->ret_type;
	uint32_t extra = call->argc > max_args ? call->argc - max_args : 0;
	uint32_t avail = fn->param_count > max_args ? fn->param_count - max_args : 0;

	while (ret < end && ret->op == IR_LABEL) ret++;
	if (ret >= end || ret->op != IR_RET || extra > avail) return 0;
	if (type_is_float(from) || type_is_float(to)) return 0;
	if (call_has_float_args(ir, fn, call)) return 0;
	if (ret->src1 != call->dst) return 0;
	if (call->dst != NO_REG && regs[call->dst].uses != 1) return 0;
	if (ctx->edges[at].fall) return 0;
	return from == to || (types[from].size == 8 && types[to].size == 8);
}

int cg_is_silent (Reg *regs, const uint8_t *dead, IRInstr *i)
{
	if (i->op == IR_NOP) return 1;
	if (i->dst == NO_REG) return 0;
	if (dead && *dead) return 1;
	if (regs[i->dst].cstate == VR_CONST || regs[i->dst].cstate == VR_ALIAS
			|| regs[i->dst].cstate == VR_GLOBAL)
		return 1;
	return regs[i->dst].uses == 0 && is_deletable[i->op];
}

