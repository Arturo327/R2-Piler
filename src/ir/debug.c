#include "ir/ir.h"
#include "ir/internal.h"

#include <string.h>

typedef struct NodePos {
	uint32_t file;
	uint16_t line;
	uint16_t col;
} NodePos;

typedef struct VarInfo {
	NodePos pos;
	uint32_t sym;
	uint32_t fn;
	uint16_t len;
	uint16_t param_idx;
	uint8_t kind;
} VarInfo;

typedef struct DebugCtx {
	IR *ir;
	Sema *sema;
	uint32_t *files;
} DebugCtx;

static uint32_t push_var (IR *ir, const IRDVar *v)
{
	if (ir->debug.var_count == ir->debug.var_cap) {
		uint32_t cap = ir->debug.var_cap ? ir->debug.var_cap * 2 : 32;

		ir->debug.vars = arena_realloc(ir->arena, ir->debug.vars,
				ir->debug.var_cap * sizeof(IRDVar), cap * sizeof(IRDVar));
		ir->debug.var_cap = cap;
	}
	uint32_t idx = ir->debug.var_count++;

	ir->debug.vars[idx] = *v;
	return idx;
}

static uint32_t push_file (IR *ir, const char *path)
{
	for (uint32_t i = 0; i < ir->debug.file_count; i++)
		if (strcmp(ir->debug.files[i], path) == 0) return i;
	if (ir->debug.file_count == ir->debug.file_cap) {
		uint32_t cap = ir->debug.file_cap ? ir->debug.file_cap * 2 : 4;

		ir->debug.files = arena_realloc(ir->arena, ir->debug.files,
				ir->debug.file_cap * sizeof(char *), cap * sizeof(char *));
		ir->debug.file_cap = cap;
	}
	uint32_t idx = ir->debug.file_count++;

	ir->debug.files[idx] = path;
	return idx;
}

static uint32_t push_scope (IR *ir, const IRScope *s)
{
	if (ir->debug.scope_count == ir->debug.scope_cap) {
		uint32_t cap = ir->debug.scope_cap ? ir->debug.scope_cap * 2 : 16;

		ir->debug.scopes = arena_realloc(ir->arena, ir->debug.scopes,
				ir->debug.scope_cap * sizeof(IRScope), cap * sizeof(IRScope));
		ir->debug.scope_cap = cap;
	}
	uint32_t idx = ir->debug.scope_count++;

	ir->debug.scopes[idx] = *s;
	return idx;
}

static void push_vdecl (IR *ir, const IRVarDecl *v)
{
	if (ir->debug.vdecl_count == ir->debug.vdecl_cap) {
		uint32_t cap = ir->debug.vdecl_cap ? ir->debug.vdecl_cap * 2 : 32;

		ir->debug.vdecls = arena_realloc(ir->arena, ir->debug.vdecls,
				ir->debug.vdecl_cap * sizeof(IRVarDecl), cap * sizeof(IRVarDecl));
		ir->debug.vdecl_cap = cap;
	}
	ir->debug.vdecls[ir->debug.vdecl_count++] = *v;
}

uint32_t debug_open_fn (IR *ir, uint32_t fn)
{
	IRScope s = { .fn = fn, .start = 0, .end = 0, .parent = NO_REG };

	if (!ir->dwarf) return NO_REG;
	return push_scope(ir, &s);
}

uint32_t debug_open_scope (IR *ir, uint32_t start)
{
	if (!ir->dwarf) return NO_REG;
	IRScope *parent = ir->debug.scopes + ir->cur_scope;
	IRScope s = { .fn = parent->fn, .start = start, .end = start,
		.parent = ir->cur_scope };

	return push_scope(ir, &s);
}

void debug_close_scope (IR *ir, uint32_t end)
{
	if (!ir->dwarf || ir->cur_scope == NO_REG) return;
	ir->debug.scopes[ir->cur_scope].end = end;
}

void debug_var_decl (IR *ir, uint32_t sym)
{
	if (!ir->dwarf || ir->cur_scope == NO_REG) return;
	IRScope *sc = ir->debug.scopes + ir->cur_scope;
	IRVarDecl v = { .sym = sym, .scope = ir->cur_scope,
		.instr = ir->instr_count - ir->fns[sc->fn].start };

	push_vdecl(ir, &v);
}

void debug_remap_fn (IR *ir, uint32_t fn, const uint32_t *map,
		uint32_t count)
{
	if (!ir->dwarf) return;
	for (uint32_t i = 0; i < ir->debug.scope_count; i++) {
		IRScope *s = ir->debug.scopes + i;

		if (s->fn != fn) continue;
		s->start = map[s->start <= count ? s->start : count];
		s->end = map[s->end <= count ? s->end : count];
	}
	for (uint32_t i = 0; i < ir->debug.vdecl_count; i++) {
		IRVarDecl *v = ir->debug.vdecls + i;
		IRScope *s;

		if (v->scope >= ir->debug.scope_count) continue;
		s = ir->debug.scopes + v->scope;
		if (s->fn != fn) continue;
		v->instr = map[v->instr <= count ? v->instr : count];
	}
	for (uint32_t i = 0; i < ir->debug.var_count; i++) {
		IRDVar *v = ir->debug.vars + i;

		if (v->fn == fn && v->kind == DW_VAR_LOCAL)
			v->decl = map[v->decl <= count ? v->decl : count];
	}
}

static uint32_t fn_scope (IR *ir, uint32_t fn)
{
	for (uint32_t i = 0; i < ir->debug.scope_count; i++)
		if (ir->debug.scopes[i].fn == fn
				&& ir->debug.scopes[i].parent == NO_REG) return i;
	return NO_REG;
}

static IRVarDecl *find_vdecl (IR *ir, uint32_t sym)
{
	for (uint32_t i = 0; i < ir->debug.vdecl_count; i++)
		if (ir->debug.vdecls[i].sym == sym) return ir->debug.vdecls + i;
	return NULL;
}

static void add_ret (IR *ir, uint32_t fn, uint32_t ret)
{
	uint32_t count = ast_ret_count(ir->ast, ret);
	IRDRet d = { .fn = fn, .count = (uint16_t)count };

	d.types = arena_alloc(ir->arena, count * sizeof(TypeId));
	for (uint32_t i = 0; i < count; i++)
		d.types[i] = ret_slot_type(ir->ast->nodes[ast_ret_at(ir->ast, ret, i)].data_type);
	if (ir->debug.ret_count == ir->debug.ret_cap) {
		uint32_t cap = ir->debug.ret_cap ? ir->debug.ret_cap * 2 : 8;

		ir->debug.rets = arena_realloc(ir->arena, ir->debug.rets,
				ir->debug.ret_cap * sizeof(IRDRet), cap * sizeof(IRDRet));
		ir->debug.ret_cap = cap;
	}
	ir->debug.rets[ir->debug.ret_count++] = d;
}

static int decl_has_node (IR *ir, ImportedDecl *it, uint32_t node)
{
	uint32_t next = ir->ast->nodes[it->node].next_bro;

	if (node < it->node) return 0;
	if (next != NO_NODE && node >= next) return 0;
	return 1;
}

static void import_pos (DebugCtx *d, uint32_t node, NodePos *pos)
{
	for (uint32_t m = 0; m < d->sema->module_count; m++) {
		ImportModule *mod = d->sema->modules + m;

		for (uint16_t i = 0; i < mod->item_count; i++) {
			ImportedDecl *it = mod->items + i;

			if (!it->line || !decl_has_node(d->ir, it, node)) continue;
			pos->file = d->files[m];
			pos->line = it->line;
			pos->col = it->col;
			return;
		}
	}
}

static void node_pos (DebugCtx *d, uint32_t node, NodePos *pos)
{
	ASTNode *n = d->ir->ast->nodes + node;

	pos->file = 0;
	pos->line = n->line;
	pos->col = n->col;
	if (n->flags & NODE_FLAG_IMPORT_BODY) import_pos(d, node, pos);
}

static void add_var (DebugCtx *d, const VarInfo *info)
{
	IR *ir = d->ir;
	Symbol *s = ir->symtab->symbols + info->sym;
	IRDVar v = {0};

	if (info->sym == NO_SYMBOL || !s->name) return;
	for (uint32_t i = 0; i < ir->debug.var_count; i++)
		if (ir->debug.vars[i].sym == info->sym) return;
	v.name = s->name;
	v.len = info->len;
	v.line = info->pos.line;
	v.col = info->pos.col;
	v.file = (uint16_t)info->pos.file;
	v.type = s->type;
	v.sym = info->sym;
	v.reg = info->kind == DW_VAR_GLOBAL ? NO_REG : s->ir_id;
	v.global = info->kind == DW_VAR_GLOBAL ? s->ir_id : NO_REG;
	v.fn = info->fn;
	if (info->fn < ir->fn_count) {
		v.start = ir->fns[info->fn].start;
		v.end = v.start + ir->fns[info->fn].count;
	}
	v.param_idx = info->param_idx;
	v.kind = info->kind;
	if (info->kind == DW_VAR_GLOBAL) {
		v.scope = NO_REG;
		v.decl = 0;
	} else if (info->kind == DW_VAR_PARAM) {
		v.scope = fn_scope(ir, info->fn);
		v.decl = 0;
	} else {
		IRVarDecl *vd = find_vdecl(ir, info->sym);

		v.scope = vd ? vd->scope : fn_scope(ir, info->fn);
		v.decl = vd ? vd->instr : 0;
	}
	push_var(ir, &v);
}

static void walk_vars (DebugCtx *d, uint32_t node, uint32_t fn)
{
	ASTNode *n = d->ir->ast->nodes + node;
	NodePos pos;
	VarInfo info;

	if (n->type == NODE_VAR_DEC || n->type == NODE_ARR_DEC) {
		node_pos(d, node, &pos);
		info = (VarInfo){ .pos = pos, .sym = n->sym, .fn = fn,
			.len = n->len, .kind = DW_VAR_LOCAL };
		add_var(d, &info);
	}
	for (uint32_t c = n->child; c != NO_NODE;
			c = d->ir->ast->nodes[c].next_bro) {
		walk_vars(d, c, fn);
	}
}

static void collect_params (DebugCtx *d, uint32_t args, uint32_t fn)
{
	uint32_t p = d->ir->ast->nodes[args].child;
	uint16_t idx = 0;

	for (; p != NO_NODE; p = d->ir->ast->nodes[p].next_bro) {
		ASTNode *param = d->ir->ast->nodes + p;
		NodePos pos;
		VarInfo info;

		node_pos(d, p, &pos);
		info = (VarInfo){ .pos = pos, .sym = param->sym, .fn = fn,
			.len = param->len, .param_idx = idx++, .kind = DW_VAR_PARAM };
		add_var(d, &info);
	}
}

static void collect_fn (DebugCtx *d, uint32_t node, uint32_t fn)
{
	ASTNode *n = d->ir->ast->nodes + node;
	uint32_t args = n->child;
	uint32_t ret = d->ir->ast->nodes[args].next_bro;
	uint32_t body = d->ir->ast->nodes[ret].next_bro;

	collect_params(d, args, fn);
	if (body != NO_NODE) walk_vars(d, body, fn);
	if (ret != NO_NODE && ast_ret_count(d->ir->ast, ret) > 1)
		add_ret(d->ir, fn, ret);
}

static void collect_globals (DebugCtx *d)
{
	IR *ir = d->ir;

	for (uint32_t i = ir->ast->nodes[0].child; i != NO_NODE;
			i = ir->ast->nodes[i].next_bro) {
		ASTNode *n = ir->ast->nodes + i;
		NodePos pos;
		VarInfo info;

		if (n->type != NODE_VAR_DEC && n->type != NODE_ARR_DEC) continue;
		node_pos(d, i, &pos);
		info = (VarInfo){ .pos = pos, .sym = n->sym, .fn = NO_REG,
			.len = n->len, .kind = DW_VAR_GLOBAL };
		add_var(d, &info);
	}
}

static void collect_class_fns (DebugCtx *d, ASTNode *cls, uint32_t fn)
{
	IR *ir = d->ir;

	for (uint32_t m = cls->child; m != NO_NODE; m = ir->ast->nodes[m].next_bro) {
		ASTNode *method = ir->ast->nodes + m;

		if (method->type != NODE_FN_DEC || method->sym == NO_SYMBOL) continue;
		if (ir->symtab->symbols[method->sym].ir_id == fn)
			collect_fn(d, m, fn);
	}
}

static void collect_fn_at (DebugCtx *d, uint32_t node, uint32_t fn)
{
	IR *ir = d->ir;
	ASTNode *n = ir->ast->nodes + node;

	if (n->type == NODE_FN_DEC && !(n->flags & NODE_FLAG_IMPORTED)
			&& n->sym != NO_SYMBOL
			&& ir->symtab->symbols[n->sym].ir_id == fn) {
		collect_fn(d, node, fn);
	}
	if (n->type == NODE_CLASS_DEC) collect_class_fns(d, n, fn);
}

static void collect_all_fns (DebugCtx *d)
{
	for (uint32_t f = 0; f < d->ir->fn_count; f++) {
		uint32_t node = d->sema->ast->nodes[0].child;

		while (node != NO_NODE) {
			collect_fn_at(d, node, f);
			node = d->ir->ast->nodes[node].next_bro;
		}
	}
}

void debug_add_inline (IR *ir, const IRDInline *inl)
{
	if (ir->debug.inline_count == ir->debug.inline_cap) {
		uint32_t cap = ir->debug.inline_cap ? ir->debug.inline_cap * 2 : 16;

		ir->debug.inlines = arena_realloc(ir->arena, ir->debug.inlines,
				ir->debug.inline_cap * sizeof(IRDInline), cap * sizeof(IRDInline));
		ir->debug.inline_cap = cap;
	}
	ir->debug.inlines[ir->debug.inline_count++] = *inl;
}

void debug_build (IR *ir, Sema *sema)
{
	DebugCtx d = { .ir = ir, .sema = sema };

	d.files = arena_alloc(ir->arena, (sema->module_count + 1) * sizeof(uint32_t));
	push_file(ir, ir->source ? ir->source : "");
	for (uint32_t m = 0; m < sema->module_count; m++) {
		ImportModule *mod = sema->modules + m;
		const char *path = mod->source ? mod->source : mod->path;

		d.files[m] = push_file(ir, path ? path : "");
	}
	collect_globals(&d);
	collect_all_fns(&d);
}
