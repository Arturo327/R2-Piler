#include "ir/ir.h"
#include "ir/internal.h"
#include "mangle/mangle.h"
#include "mangle/signature.h"
#include "parser/operators.h"

#include <stdio.h>
#include <string.h>

static uint32_t push_instr (IR *ir, const IRInstr *instr)
{
	if (ir->instr_count >= ir->instr_cap) {
		uint32_t old_cap = ir->instr_cap;
		ir->instr_cap <<= 1;
		ir->instrs = arena_realloc_block(ir->arena, ir->instrs,
				old_cap * sizeof(IRInstr), ir->instr_cap * sizeof(IRInstr));
		ir->origins = arena_realloc_block(ir->arena, ir->origins,
				old_cap * sizeof(uint8_t), ir->instr_cap * sizeof(uint8_t));
		ir->origin_ids = arena_realloc_block(ir->arena, ir->origin_ids,
				old_cap * sizeof(uint32_t), ir->instr_cap * sizeof(uint32_t));
	}

	uint32_t idx = ir->instr_count++;
	ir->instrs[idx] = *instr;
	ir->instrs[idx].line = ir->cur_line;
	ir->instrs[idx].col = ir->cur_col;
	ir->origins[idx] = IR_ORIGIN_NONE;
	ir->origin_ids[idx] = NO_REG;
	return idx;
}

uint32_t push_instr_origin (IR *ir, const IRInstr *instr, uint8_t origin, uint32_t id)
{
	uint32_t idx = push_instr(ir, instr);

	ir->origins[idx] = origin;
	ir->origin_ids[idx] = id;
	return idx;
}

uint32_t push_fn (IR *ir, const IRFn *fn)
{
	if (ir->fn_count >= ir->fn_cap) {
		uint32_t old_cap = ir->fn_cap;
		ir->fn_cap <<= 1;
		ir->fns = arena_realloc(ir->arena, ir->fns, old_cap * sizeof(IRFn),
				ir->fn_cap * sizeof(IRFn));
	}

	uint32_t idx = ir->fn_count++;

	ir->fns[idx] = *fn;
	if (!ir->fns[idx].decl) ir->fns[idx].decl = NO_NODE;
	if (!ir->fns[idx].sret) ir->fns[idx].sret = NO_REG;
	return idx;
}

static uint32_t push_global (IR *ir, const IRGlobal *global)
{
	if (ir->global_count >= ir->global_cap) {
		uint32_t old_cap = ir->global_cap;
		ir->global_cap <<= 1;
		ir->globals = arena_realloc(ir->arena, ir->globals, old_cap * sizeof(IRGlobal),
				ir->global_cap * sizeof(IRGlobal));
	}

	uint32_t idx = ir->global_count++;
	ir->globals[idx] = *global;
	return idx;
}

uint32_t ir_declare_scratch_global (IR *ir, const char *name)
{
	IRGlobal global = {0};

	global.name = (char *)name;
	global.sym = (char *)name;
	global.len = (uint16_t)strlen(name);
	global.type = TYPE_i64;
	return push_global(ir, &global);
}

static uint32_t push_string (IR *ir, IRString string)
{
	if (ir->string_count >= ir->string_cap) {
		uint32_t old_cap = ir->string_cap;
		ir->string_cap = old_cap ? old_cap << 1 : 8;
		ir->strings = arena_realloc(ir->arena, ir->strings,
				old_cap * sizeof(IRString), ir->string_cap * sizeof(IRString));
	}

	uint32_t idx = ir->string_count++;
	ir->strings[idx] = string;
	return idx;
}

static const IRInstr blank_instr = {
	.dst = NO_REG,
	.src1 = NO_REG,
	.src2 = NO_REG
};

const uint8_t is_deletable[IR_COUNT] =
{
	[IR_CONST] = 1, [IR_ADDR_LOCAL] = 1, [IR_ADDR_GLOBAL] = 1, [IR_STR_LIT] = 1,
	[IR_LD_PTR] = 1, [IR_LD_LOCAL] = 1, [IR_FN_ADDR] = 1,
	[IR_MOVE] = 1, [IR_EXTEND] = 1, [IR_CVT] = 1, [IR_SELECT] = 1,
	[IR_ADD] = 1, [IR_SUB] = 1, [IR_MUL] = 1,
	[IR_AND_A] = 1, [IR_OR_A] = 1, [IR_XOR] = 1,
	[IR_RS] = 1, [IR_LS] = 1, [IR_NEG] = 1,
	[IR_NOT_A] = 1, [IR_NOT_L] = 1, [IR_EQ] = 1,
	[IR_NE] = 1, [IR_GT] = 1, [IR_GE] = 1,
	[IR_LT] = 1, [IR_LE] = 1, [IR_LD_GLOBAL] = 1
};

uint32_t new_reg (IR *ir, TypeId type)
{
	uint32_t r = ir->reg_count++;

	if (r >= ir->reg_type_cap) {
		uint32_t old = ir->reg_type_cap;
		uint32_t cap = old ? old << 1 : 64;

		ir->reg_types = old ? arena_realloc_block(ir->arena, ir->reg_types,
				old * sizeof(TypeId), cap * sizeof(TypeId))
			: arena_alloc_block(ir->arena, cap * sizeof(TypeId));
		ir->reg_type_cap = cap;
	}
	if (r >= ir->addressed_cap) {
		uint32_t old = ir->addressed_cap;
		uint32_t cap = old ? old << 1 : 64;

		ir->addressed = old ? arena_realloc_block(ir->arena, ir->addressed,
				old * sizeof(uint8_t), cap * sizeof(uint8_t))
			: arena_alloc_block(ir->arena, cap * sizeof(uint8_t));
		ir->addressed_cap = cap;
	}
	ir->reg_types[r] = type;
	ir->addressed[r] = 0;
	return r;
}

static TypeId result_type (uint8_t op, TypeId type)
{
	if (op >= IR_EQ && op <= IR_LE) return TYPE_i64;
	if (op == IR_NOT_L) return TYPE_i64;
	return type;
}

static void init_dep_list (IR *ir, Sema *sema, Arena *arena)
{
	ir->init_dep_count = 0;
	ir->init_deps = arena_alloc(arena, sizeof(uint32_t) * ((size_t)sema->module_count + 1u));
	for (uint32_t i = 0; i < sema->module_count; i++) {
		ImportModule *m = sema->modules + i;

		if (!m->direct || !m->has_init || m->init_node == NO_NODE) continue;
		uint32_t sym = sema->ast->nodes[m->init_node].sym;

		if (sym != NO_SYMBOL) ir->init_deps[ir->init_dep_count++] = sym;
	}
}

static void destroy_dep_push (IR *ir, Sema *sema, uint32_t mi)
{
	ImportModule *m = sema->modules + mi;
	uint32_t sym;

	if (!m->has_destroy || m->destroy_node == NO_NODE) return;
	sym = sema->ast->nodes[m->destroy_node].sym;
	if (sym == NO_SYMBOL) return;
	for (uint32_t i = 0; i < ir->destroy_dep_count; i++)
		if (ir->destroy_deps[i] == sym) return;
	ir->destroy_deps[ir->destroy_dep_count++] = sym;
}

static void destroy_dep_list (IR *ir, Sema *sema, Arena *arena)
{
	ir->destroy_dep_count = 0;
	ir->destroy_deps = arena_alloc(arena, sizeof(uint32_t) * ((size_t)sema->module_count + 1u));
	for (uint32_t i = sema->module_order_count; i > 0; i--)
		destroy_dep_push(ir, sema, sema->module_order[i - 1]);
	for (uint32_t i = sema->module_count; i > 0; i--)
		destroy_dep_push(ir, sema, i - 1);
}

static void init_buffers (IR *ir, Arena *arena)
{
	uint32_t nodes = ir->ast->count ? ir->ast->count : 1;

	ir->desc = arena_alloc(arena, sizeof(uint32_t) * nodes);
	ir->desc_gen = arena_alloc(arena, sizeof(uint32_t) * nodes);
	memset(ir->desc_gen, 0, sizeof(uint32_t) * nodes);
	ir->desc_epoch = 0;
	ir->reg_types = NULL;
	ir->reg_type_cap = 0;
	ir->addressed = NULL;
	ir->addressed_cap = 0;

	ir->instr_count = 0;
	ir->instr_cap = 256;
	ir->instrs = arena_alloc_block(arena, sizeof(IRInstr) * ir->instr_cap);
	ir->origins = arena_alloc_block(arena, sizeof(uint8_t) * ir->instr_cap);
	ir->origin_ids = arena_alloc_block(arena, sizeof(uint32_t) * ir->instr_cap);
	ir->defer_count = 0;
	ir->defer_cap = 0;
	ir->defers = NULL;
	ir->defer_stack = NULL;
	ir->defer_depth = 0;
	ir->defer_stack_cap = 0;
	ir->destroy_fn = NO_REG;
	ir->destroy_all_fn = NO_REG;
	ir->destroy_done_global = NO_REG;
	ir->cur_fn = NO_REG;
	ir->defer_expanded = 0;

	ir->fn_count = 0;
	ir->fn_cap = 16;
	ir->fns = arena_alloc(arena, sizeof(IRFn) * ir->fn_cap);

	ir->global_count = 0;
	ir->global_cap = 16;
	ir->globals = arena_alloc(arena, sizeof(IRGlobal) * ir->global_cap);

	ir->string_count = 0;
	ir->string_cap = 0;
	ir->strings = NULL;
	ir->jtable_count = 0;
	ir->jtable_cap = 8;
	ir->jtables = arena_alloc(arena, sizeof(IRJumpTable) * ir->jtable_cap);
	ir->string_tab = NULL;
	ir->string_tab_cap = 0;
}

void ir_init (IR *ir, Arena *arena, Sema *sema, int use_select, const char *mod)
{
	ir->arena = arena;
	ir->mod = mod ? mod : "";
	ir->target = "";
	ir->ast = sema->ast;
	ir->symtab = &sema->table;
	ir->global_releases = sema->global_releases;
	ir->global_release_count = sema->global_release_count;
	ir->type_fx = sema->type_fx;
	ir->type_fx_count = sema->type_fx_count;
	ir->init_order = sema->init_order;
	ir->init_order_count = sema->init_order_count;
	ir->statics = sema->statics;
	ir->static_count = sema->static_count;

	ir->init_fn = 0;
	if (ir->dwarf) {
		memset(&ir->debug, 0, sizeof(ir->debug));
		ir->cur_line = 0;
		ir->cur_col = 0;
		ir->cur_scope = NO_REG;
	}
	ir->fn_malloc = 0;
	ir->fn_free = 0;
	ir->alloc_sym = sema->alloc_sym;
	ir->dealloc_sym = sema->dealloc_sym;
	ir->alloc_link = sema->alloc_link;
	ir->dealloc_link = sema->dealloc_link;
	ir->alloc_fn = NO_REG;
	ir->dealloc_fn = NO_REG;
	init_dep_list(ir, sema, arena);
	destroy_dep_list(ir, sema, arena);
	ir->destroy_globs_point = 0;
	ir->reg_count = 0;
	ir->label_count = 0;
	ir->loops = NULL;
	ir->loop_count = 0;
	ir->loop_cap = 0;
	ir->use_select = use_select;
	ir->no_tail = 0;
	ir->scalarize = 0;
	ir->init_dirty = 0;
	ir->main_style = MAIN_NONE;
	ir->sret = NO_REG;
	ir->nrvo = NO_SYMBOL;
	ir->ret_node = NO_NODE;
	ir->type_vt = arena_alloc(arena, sizeof(uint32_t) * (type_count + 1u));
	ir->type_vt_cap = type_count + 1u;
	memset(ir->type_vt, 0xFF, sizeof(uint32_t) * ir->type_vt_cap);
	ir->temps = NULL;
	ir->temp_count = 0;
	ir->temp_cap = 0;
	init_buffers(ir, arena);

	ir->reg_types = NULL;
	ir->reg_type_cap = 0;
	ir->addressed = NULL;
	ir->addressed_cap = 0;
}

int fn_uses_sret (IR *ir, uint32_t ret)
{
	TypeId t = ir->ast->nodes[ret].data_type;

	if (ir->ast->nodes[ret].child != NO_NODE) return 1;
	if (type_dyn_rank(t) > 0) return 1;
	return type_is_struct_like(t) && !struct_eightbytes(t);
}

TypeId ret_slot_type (TypeId t)
{
	if (type_kind(t) == TK_ARRAY && type_dyn_rank(t) == 0)
		return type_ptr_to(type_flat_element(t));
	return t;
}

uint32_t ret_off (IR *ir, uint32_t ret, uint32_t i)
{
	uint32_t off = 0;

	for (uint32_t k = 0; k < i; k++) {
		uint32_t size = types[ret_slot_type(ir->ast->nodes[ast_ret_at(ir->ast, ret, k)].data_type)].size;

		off += (size + 7u) & ~7u;
	}
	return off;
}

TypeId ret_buf_type (IR *ir, uint32_t ret)
{
	if (ast_ret_count(ir->ast, ret) > 1)
		return type_array_of(TYPE_u64, ret_off(ir, ret, ast_ret_count(ir->ast, ret)) / 8);
	return ret_slot_type(ir->ast->nodes[ret].data_type);
}

uint32_t call_ret_node (IR *ir, ASTNode *call)
{
	if (call->sym == NO_SYMBOL) return NO_NODE;

	uint32_t decl = ir->symtab->symbols[call->sym].decl;
	if (decl == NO_NODE) return NO_NODE;
	return ir->ast->nodes[ir->ast->nodes[decl].child].next_bro;
}

uint32_t call_ret_count (IR *ir, ASTNode *call)
{
	if (call->flags & NODE_FLAG_INDIRECT) return types[types[call->sym].base].ret_count;

	uint32_t ret = call_ret_node(ir, call);
	if (ret == NO_NODE) return 0;
	if (ir->ast->nodes[ret].data_type == TYPE_VOID
			&& ir->ast->nodes[ret].child == NO_NODE) return 0;
	return ast_ret_count(ir->ast, ret);
}

TypeId call_ret_type (IR *ir, ASTNode *call, uint32_t i)
{
	if (call->flags & NODE_FLAG_INDIRECT) {
		TypeId sig = types[call->sym].base;

		if (type_kind(sig) != TK_FN || i >= types[sig].ret_count)
			return TYPE_VOID;
		return types[sig].rets[i];
	}
	return ir->ast->nodes[ast_ret_at(ir->ast, call_ret_node(ir, call), i)].data_type;
}

uint32_t call_ret_off (IR *ir, ASTNode *call, uint32_t i)
{
	uint32_t off = 0;

	for (uint32_t k = 0; k < i; k++) {
		uint32_t size = types[ret_slot_type(call_ret_type(ir, call, k))].size;

		off += (size + 7u) & ~7u;
	}
	return off;
}

int call_uses_sret (IR *ir, ASTNode *call)
{
	uint32_t count = call_ret_count(ir, call);

	if (!count) return 0;
	TypeId t = call_ret_type(ir, call, 0);
	if (count > 1) return 1;
	if (type_dyn_rank(t) > 0) return 1;
	return type_is_struct_like(t) && !struct_eightbytes(t);
}

TypeId call_buf_type (IR *ir, ASTNode *call)
{
	uint32_t count = call_ret_count(ir, call);

	if (count > 1)
		return type_array_of(TYPE_u64, call_ret_off(ir, call, count) / 8);
	return ret_slot_type(call_ret_type(ir, call, 0));
}

TypeId call_ret_abi (IR *ir, ASTNode *call)
{
	if (call_uses_sret(ir, call)) return TYPE_VOID;
	TypeId t = call_ret_type(ir, call, 0);
	if (type_kind(t) == TK_ARRAY) return type_ptr_to(type_flat_element(t));
	if (struct_eightbytes(t)) return TYPE_u64;
	return t;
}

uint32_t call_param_slots (IR *ir, ASTNode *call)
{
	const Type *fn = types + types[call->sym].base;
	uint32_t count = (uint32_t)call_uses_sret(ir, call);

	for (uint16_t i = 0; i < fn->param_count; i++) {
		TypeId t = fn->params[i];

		count += struct_eightbytes(t) ? struct_eightbytes(t)
				: 1u + (uint32_t)type_dyn_rank(t);
	}
	return count;
}

static uint32_t param_slots (IR *ir, ASTNode *n)
{
	uint32_t ret = ir->ast->nodes[n->child].next_bro;
	uint32_t count = (uint32_t)fn_uses_sret(ir, ret);
	uint32_t p = ir->ast->nodes[n->child].child;

	while (p != NO_NODE) {
		TypeId t = ir->ast->nodes[p].data_type;

		count += struct_eightbytes(t) ? struct_eightbytes(t)
				: 1u + (uint32_t)type_dyn_rank(t);
		p = ir->ast->nodes[p].next_bro;
	}
	return count;
}

static char *decl_symbol (IR *ir, ASTNode *n, int is_extern,
		const char *pub_kind, const char *priv_kind)
{
	MangleName m = { .mod = ir->mod, .a = n->str, .alen = n->len };

	if (is_extern || (n->flags & NODE_FLAG_EXPORT))
		return mangle_plain(ir->arena, n->str, n->len);
	m.kind = (n->flags & NODE_FLAG_PUB) ? pub_kind : priv_kind;
	return mangle_symbol(ir->arena, &m);
}

static int method_public (IR *ir, ASTNode *n, Symbol *sym);

static char *method_name (IR *ir, ASTNode *n, Symbol *sym, uint16_t *len)
{
	Type *cls = types + sym->owner;
	size_t cap;
	char *name;
	int at;

	if (n->op != OP_NONE) {
		const char *canon = op_canon(n->op);

		cap = (size_t)cls->len + strlen(canon) + 8;
		name = arena_alloc(ir->arena, cap);
		at = snprintf(name, cap, "%.*s::op$%s", (int)cls->len, cls->name, canon);
	} else {
		cap = (size_t)cls->len + (size_t)n->len + 3;
		name = arena_alloc(ir->arena, cap);
		at = snprintf(name, cap, "%.*s::%.*s", (int)cls->len, cls->name,
				(int)n->len, n->str);
	}
	*len = (uint16_t)at;
	return name;
}

static char *method_symbol (IR *ir, ASTNode *n, Symbol *sym)
{
	uint32_t idx = (uint32_t)(n - ir->ast->nodes);

	if (sym->is_instance && sym->link) return (char *)sym->link;
	if (n->op != OP_NONE || (n->flags & (NODE_FLAG_INIT | NODE_FLAG_DESTROY)))
		return class_special_symbol(ir->arena, ir->ast, ir->mod, sym->owner, idx, sym->link);
	MangleMethod m = { sym->link, idx, sym->owner, method_public(ir, n, sym) };

	return method_symbol_name(ir->arena, ir->ast, ir->mod, &m);
}

static int method_public (IR *ir, ASTNode *n, Symbol *sym)
{
	uint32_t decl = types[sym->owner].decl;
	if (n->flags & NODE_FLAG_PRIV) return 0;
	if (decl >= ir->ast->count) return 0;
	uint16_t flags = ir->ast->nodes[decl].flags;
	return (flags & (NODE_FLAG_PUB | NODE_FLAG_EXPORT)) != 0;
}

static int main_ptr_ptr (TypeId t)
{
	TypeId u = type_unconst_of(t);

	if (type_kind(u) != TK_PTR) return 0;
	return type_kind(type_unconst_of(types[u].base)) == TK_PTR;
}

static uint8_t main_style (IR *ir, ASTNode *n)
{
	uint32_t first = ir->ast->nodes[n->child].child;
	uint32_t second = first == NO_NODE ? NO_NODE : ir->ast->nodes[first].next_bro;

	if (first == NO_NODE) return MAIN_NONE;
	TypeId t = ir->ast->nodes[first].data_type;
	if (second != NO_NODE) {
		TypeId v = ir->ast->nodes[second].data_type;

		return main_ptr_ptr(v) ? (t == TYPE_i64 ? MAIN_ARGV64 : MAIN_ARGV32) : MAIN_NONE;
	}
	if (type_kind(type_unconst_of(t)) == TK_SLICE) return MAIN_SLICE;
	return t == TYPE_i64 ? MAIN_ARGC64 : MAIN_ARGC32;
}

static char *fn_symbol (IR *ir, ASTNode *n, int is_extern, Symbol *sym)
{
	uint32_t idx = (uint32_t)(n - ir->ast->nodes);
	if (sym->link) return (char *)sym->link;
	char *base = decl_symbol(ir, n, is_extern, "pf", "f");

	if (is_extern || (n->flags & NODE_FLAG_EXPORT)) return base;
	if (!(n->flags & NODE_FLAG_PUB)
			&& !fn_name_shared(ir->ast, ir->ast->nodes[0].child, idx, 0))
		return base;

	char *sig = fn_signature_suffix(ir->arena, ir->ast, ir->mod, idx);
	return mangle_with_signature(ir->arena, base, sig);
}

static uint32_t declare_fn (IR *ir, ASTNode *n, Symbol *sym)
{
	IRFn fn = {0};
	uint32_t ret = ir->ast->nodes[n->child].next_bro;
	int method = (n->flags & NODE_FLAG_METHOD) != 0;

	fn.name = method ? method_name(ir, n, sym, &fn.len) : n->str;
	if (!method) fn.len = n->len;

	if (fn_uses_sret(ir, ret)) fn.ret_type = TYPE_VOID;
	else if (type_kind(sym->type) == TK_ARRAY)
		fn.ret_type = type_ptr_to(type_flat_element(sym->type));
	else if (struct_eightbytes(sym->type)) fn.ret_type = TYPE_u64;
	else fn.ret_type = sym->type;

	fn.param_count = param_slots(ir, n);
	fn.is_extern = (n->flags & NODE_FLAG_IMPORTED)
			|| (!method && n->type == NODE_EXTERN_FN_DEC);
	fn.is_weak = sym->is_instance && !fn.is_extern;
	fn.is_pub = method ? method_public(ir, n, sym)
			: (n->flags & NODE_FLAG_PUB) != 0;
	fn.sym = method ? method_symbol(ir, n, sym)
			: fn_symbol(ir, n, fn.is_extern, sym);
	fn.decl = (uint32_t)(n - ir->ast->nodes);
	if (!method && !fn.is_extern && n->len == 4 && !memcmp(n->str, "main", 4))
		ir->main_style = main_style(ir, n);
	return push_fn(ir, &fn);
}

static const char *global_release (IR *ir, uint32_t node)
{
	for (uint32_t i = 0; i < ir->global_release_count; i++)
		if (ir->global_releases[i].node == node) return ir->global_releases[i].sym;
	return NULL;
}

static uint32_t declare_global (IR *ir, ASTNode *n, Symbol *sym)
{
	IRGlobal global = {0};
	global.name = n->str;
	global.len = n->len;
	global.release_sym = global_release(ir, (uint32_t)(n - ir->ast->nodes));
	global.type = sym->type;
	global.is_extern = n->type == NODE_EXTERN_VAR_DEC
			|| (n->flags & NODE_FLAG_IMPORTED);
	global.is_pub = (n->flags & NODE_FLAG_PUB) != 0;
	global.is_const = type_is_const(sym->type);
	global.owns_heap = n->op == 1;
	global.sym = sym->link ? (char *)sym->link
			: decl_symbol(ir, n, global.is_extern, "pv", "v");
	return push_global(ir, &global);
}

typedef struct StaticKey {
	const char *name;
	uint32_t owner;
	uint32_t count;
	uint16_t len;
} StaticKey;

typedef struct StaticDups {
	StaticKey *tab;
	uint32_t mask;
} StaticDups;

static uint32_t static_hash (uint32_t owner, const char *name, uint16_t len)
{
	uint32_t h = 2166136261u;

	h = (h ^ owner) * 16777619u;
	for (uint16_t i = 0; i < len; i++) h = (h ^ (uint8_t)name[i]) * 16777619u;
	return h;
}

static uint32_t static_dups (StaticDups *d, uint32_t owner, const char *name, uint16_t len)
{
	uint32_t i = static_hash(owner, name, len) & d->mask;

	while (d->tab[i].count) {
		StaticKey *e = d->tab + i;

		if (e->owner == owner && e->len == len && !memcmp(e->name, name, len))
			return e->count++;
		i = (i + 1) & d->mask;
	}
	d->tab[i].owner = owner;
	d->tab[i].name = name;
	d->tab[i].len = len;
	d->tab[i].count = 1;
	return 0;
}

static StaticDups static_dups_init (IR *ir)
{
	StaticDups d;
	uint32_t cap = 16;

	while (cap < ir->static_count * 2) cap <<= 1;
	d.tab = arena_alloc(ir->arena, (size_t)cap * sizeof(StaticKey));
	memset(d.tab, 0, (size_t)cap * sizeof(StaticKey));
	d.mask = cap - 1;
	return d;
}

static uint32_t declare_static (IR *ir, uint32_t node_idx, uint32_t k, StaticDups *dups)
{
	ASTNode *n = ir->ast->nodes + node_idx;
	Symbol *sym = ir->symtab->symbols + n->sym;
	Symbol *owner = ir->symtab->symbols + sym->owner;

	size_t cap = (size_t)n->len + 24;
	char *name = arena_alloc(ir->arena, cap);
	int len = snprintf(name, cap, "sv_%u_%.*s", k, (int)n->len, n->str);

	MangleName m = {
		.kind = "sv", .mod = ir->mod, .a = owner->name,
		.alen = owner->len, .b = n->str, .blen = n->len,
		.dup = static_dups(dups, sym->owner, n->str, n->len)
	};
	IRGlobal global = {0};

	global.name = name;
	global.len = (uint16_t)len;
	global.type = sym->type;
	global.sym = mangle_symbol(ir->arena, &m);
	return push_global(ir, &global);
}

static void declare_class_fns (IR *ir, ASTNode *cls)
{
	for (uint32_t m = cls->child; m != NO_NODE; m = ir->ast->nodes[m].next_bro) {
		ASTNode *fn = ir->ast->nodes + m;

		if (fn->type != NODE_FN_DEC) continue;
		if (fn->tmpl != NO_TMPL) continue;
		Symbol *s = ir->symtab->symbols + fn->sym;

		s->ir_id = declare_fn(ir, fn, s);
	}
}

void declare_globals (IR *ir)
{
	uint32_t idx = ir->ast->nodes[0].child;

	while (idx != NO_NODE) {
		ASTNode *n = ir->ast->nodes + idx;

		if (n->type == NODE_CLASS_DEC) {
			declare_class_fns(ir, n);
			idx = n->next_bro;
			continue;
		}
		if (n->type == NODE_FN_DEC && n->tmpl != NO_TMPL) {
			idx = n->next_bro;
			continue;
		}
		if (n->type != NODE_FN_DEC && n->type != NODE_VAR_DEC && n->type != NODE_ARR_DEC
				&& n->type != NODE_EXTERN_FN_DEC && n->type != NODE_EXTERN_VAR_DEC) {
			idx = n->next_bro;
			continue;
		}

		Symbol *s = ir->symtab->symbols + n->sym;
		if (n->type == NODE_FN_DEC || n->type == NODE_EXTERN_FN_DEC)
			s->ir_id = declare_fn(ir, n, s);
		else s->ir_id = declare_global(ir, n, s);

		idx = n->next_bro;
	}

	StaticDups dups = static_dups_init(ir);
	for (uint32_t i = 0; i < ir->static_count; i++) {
		uint32_t node = ir->statics[i];
		Symbol *s = ir->symtab->symbols + ir->ast->nodes[node].sym;
		s->ir_id = declare_static(ir, node, i, &dups);
	}
}

static char *class_link_name (IR *ir, ASTNode *decl)
{
	if (decl->flags & (NODE_FLAG_EXPORT | NODE_FLAG_IMPORTED))
		return mangle_plain(ir->arena, decl->str, decl->len);
	MangleName m = {
		.kind = "s", .mod = ir->mod,
		.a = decl->str, .alen = decl->len
	};
	return mangle_symbol(ir->arena, &m);
}

static char *vtable_symbol (IR *ir, TypeId cls)
{
	uint32_t decl = types[cls].decl;
	ASTNode *dn = ir->ast->nodes + decl;
	char *link = class_link_name(ir, dn);
	size_t n = strlen(link) + 9u;
	char *sym = arena_alloc(ir->arena, n);

	snprintf(sym, n, "__r2_vt_%s", link);
	return sym;
}

static uint32_t find_slot_method (IR *ir, TypeId cls, uint16_t slot)
{
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		uint32_t decl = types[cls].decl;

		if (decl >= ir->ast->count) return NO_REG;
		for (uint32_t m = ir->ast->nodes[decl].child; m != NO_NODE;
				m = ir->ast->nodes[m].next_bro) {
			ASTNode *fn = ir->ast->nodes + m;

			if (fn->type != NODE_FN_DEC || fn->vslot != slot) continue;
			if (fn->sym == NO_SYMBOL) continue;
			return ir->symtab->symbols[fn->sym].ir_id;
		}
		cls = type_canon(type_unconst_of(types[cls].parent));
		if (cls >= type_count || type_kind(cls) != TK_CLASS) break;
	}
	return NO_REG;
}

uint32_t ir_class_destroy_sym (IR *ir, TypeId cls)
{
	cls = type_canon(type_unconst_of(cls));
	for (int depth = 0; depth < type_count && cls != TYPE_ERROR; depth++) {
		if (cls >= type_count || type_kind(cls) != TK_CLASS) break;
		uint32_t decl = types[cls].decl;

		if (decl < ir->ast->count) {
			for (uint32_t m = ir->ast->nodes[decl].child; m != NO_NODE;
					m = ir->ast->nodes[m].next_bro) {
				ASTNode *fn = ir->ast->nodes + m;

				if (fn->type == NODE_FN_DEC
						&& (fn->flags & NODE_FLAG_DESTROY)
						&& fn->sym != NO_SYMBOL)
					return fn->sym;
			}
		}
		TypeId parent = type_canon(type_unconst_of(types[cls].parent));

		if (parent == cls || parent >= type_count
				|| type_kind(parent) != TK_CLASS) break;
		cls = parent;
	}
	return NO_SYMBOL;
}

static char *empty_destroy_name (IR *ir)
{
	char *name = arena_alloc(ir->arena, strlen(ir->mod) + 24);

	snprintf(name, strlen(ir->mod) + 24, "__r2_empty_destroy_%s", ir->mod);
	return name;
}

static uint32_t find_empty_destroy_fn (IR *ir)
{
	char *name = empty_destroy_name(ir);

	for (uint32_t i = 0; i < ir->fn_count; i++)
		if (ir->fns[i].sym && !strcmp(ir->fns[i].sym, name)) return i;
	return NO_REG;
}

static uint32_t create_empty_destroy_fn (IR *ir)
{
	uint32_t found = find_empty_destroy_fn(ir);

	if (found != NO_REG) return found;
	char *name = empty_destroy_name(ir);
	IRFn fn = {0};

	fn.name = name;
	fn.sym = name;
	fn.len = (uint16_t)strlen(name);
	fn.ret_type = TYPE_VOID;
	fn.is_pub = 1;
	fn.reg_types = arena_alloc(ir->arena, sizeof(TypeId));
	fn.reg_types[0] = TYPE_VOID;
	fn.reg_cap = 1;
	uint32_t id = push_fn(ir, &fn);
	IRInstr r = blank_instr;

	ir->fns[id].start = ir->instr_count;
	r.op = IR_RET;
	r.src1 = NO_REG;
	r.data_type = TYPE_VOID;
	push_instr_origin(ir, &r, IR_ORIGIN_NONE, NO_REG);
	ir->fns[id].count = ir->instr_count - ir->fns[id].start;
	return id;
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

static uint32_t ir_dyn_destroy_select (IR *ir, uint32_t callee, TypeId fn_type, uint8_t origin)
{
	uint32_t empty = find_empty_destroy_fn(ir);

	if (empty == NO_REG) return callee;
	uint32_t fb = make_fn_addr(ir, empty, fn_type);
	IRInstr sel = blank_instr;

	sel.op = IR_SELECT;
	sel.dst = new_reg(ir, fn_type);
	sel.src1 = callee;
	sel.src2 = fb;
	sel.cond = callee;
	sel.data_type = fn_type;
	push_instr_origin(ir, &sel, origin, NO_REG);
	return sel.dst;
}

int ir_make_dyn_destroy (IR *ir, uint32_t ptr, TypeId cls, uint8_t origin)
{
	cls = type_canon(type_unconst_of(cls));
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return 0;
	if (!types[cls].has_vtable || !types[cls].vtable_count) return 0;
	uint32_t sym = ir_class_destroy_sym(ir, cls);
	TypeId fn_type = sym != NO_SYMBOL && sym < ir->symtab->count
			? ir->symtab->symbols[sym].fn_type : any_destroy_fn_type(ir);

	if (fn_type == TYPE_ERROR || fn_type >= type_count) return 0;
	TypeId sig = types[fn_type].base;
	uint32_t vptr = make_ld_ptr_off(ir, ptr, type_vptr_offset(cls), type_ptr_to(TYPE_VOID));
	uint32_t callee = make_ld_ptr_off(ir, vptr, 0, fn_type);

	if (sym == NO_SYMBOL)
		callee = ir_dyn_destroy_select(ir, callee, fn_type, origin);
	make_arg(ir, ptr, 0);
	IRInstr call = blank_instr;

	call.op = IR_CALL_IND;
	call.dst = NO_REG;
	call.src1 = callee;
	call.target = sig;
	call.argc = 1;
	call.data_type = TYPE_VOID;
	push_instr_origin(ir, &call, origin, NO_REG);
	return 1;
}

uint32_t ir_vtable_global (IR *ir, TypeId cls)
{
	cls = type_canon(type_unconst_of(cls));
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return NO_REG;
	if (!types[cls].has_vtable || !types[cls].vtable_count) return NO_REG;
	if (cls < ir->type_vt_cap && ir->type_vt[cls] != NO_REG)
		return ir->type_vt[cls];
	uint32_t decl = types[cls].decl;

	if (decl >= ir->ast->count) return NO_REG;
	ASTNode *dn = ir->ast->nodes + decl;
	char *sym = vtable_symbol(ir, cls);
	IRGlobal global = {0};

	global.name = sym;
	global.sym = sym;
	global.len = (uint16_t)strlen(sym);
	if (dn->flags & NODE_FLAG_IMPORTED) {
		global.is_extern = 1;
		global.type = type_ptr_to(TYPE_VOID);
	} else {
		uint16_t count = types[cls].vtable_count + 1u;
		uint32_t *table = arena_alloc(ir->arena, sizeof(uint32_t) * count);
		uint32_t dsym = ir_class_destroy_sym(ir, cls);

		table[0] = dsym != NO_SYMBOL && dsym < ir->symtab->count
				? ir->symtab->symbols[dsym].ir_id : NO_REG;
		for (uint16_t k = 1; k < count; k++)
			table[k] = find_slot_method(ir, cls, k);
		global.type = type_array_of(TYPE_u64, count);
		global.has_init = 1;
		global.init_kind = IR_INIT_TABLE;
		global.is_pub = 1;
		global.table = table;
		global.table_count = count;
	}
	uint32_t idx = push_global(ir, &global);

	if (cls < ir->type_vt_cap) ir->type_vt[cls] = idx;
	return idx;
}

void ir_declare_vtables (IR *ir)
{
	uint32_t idx = ir->ast->nodes[0].child;

	for (uint32_t t = 0; t < type_count; t++) {
		if (type_kind(t) == TK_CLASS && types[t].has_vtable
				&& ir_class_destroy_sym(ir, t) == NO_SYMBOL) {
			create_empty_destroy_fn(ir);
			break;
		}
	}

	while (idx != NO_NODE) {
		ASTNode *n = ir->ast->nodes + idx;

		if (n->type == NODE_CLASS_DEC && n->sym != NO_SYMBOL
				&& !(n->flags & NODE_FLAG_IMPORTED)) {
			TypeId cls = ir->symtab->symbols[n->sym].type;

			if (cls != TYPE_ERROR && types[cls].has_vtable)
				ir_vtable_global(ir, cls);
		}
		idx = n->next_bro;
	}
}

void ir_store_vptr (IR *ir, uint32_t addr, TypeId cls)
{
	cls = type_canon(type_unconst_of(cls));
	if (cls >= type_count || type_kind(cls) != TK_CLASS) return;
	if (!types[cls].has_vtable) return;
	uint32_t vtg = ir_vtable_global(ir, cls);

	if (vtg == NO_REG) return;
	TypeId ptr_t = type_ptr_to(TYPE_VOID);
	uint32_t dst = new_reg(ir, ptr_t);
	uint32_t voff = type_vptr_offset(cls);

	make_addr_global(ir, dst, vtg, ptr_t);
	if (voff) addr = add_offset(ir, addr, voff);
	make_str_ptr(ir, addr, dst, ptr_t);
}

void make_arg_dec (IR *ir, uint32_t dst, uint32_t idx, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_PARAM;
	i.dst = dst;
	i.target = idx;
	i.data_type = type;
	push_instr(ir, &i);
}

void make_arg (IR *ir, uint32_t val, uint32_t idx)
{
	IRInstr i = blank_instr;
	i.op = IR_ARG;
	i.src1 = val;
	i.target = idx;
	push_instr(ir, &i);
}

void make_const_into (IR *ir, uint32_t dst, int64_t val, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_CONST;
	i.dst = dst;
	i.imm64 = val;
	i.data_type = type;
	push_instr(ir, &i);
}

uint32_t make_const (IR *ir, int64_t val, TypeId type)
{
	uint32_t dst = new_reg(ir, type);
	make_const_into(ir, dst, val, type);
	return dst;
}

uint32_t make_ld_global (IR *ir, uint32_t idx, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_LD_GLOBAL;
	i.dst = new_reg(ir, type);
	i.target = idx;
	i.data_type = type;
	push_instr(ir, &i);
	return i.dst;
}

void make_str_global (IR *ir, uint32_t idx, uint32_t val, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_STR_GLOBAL;
	i.src1 = val;
	i.target = idx;
	i.data_type = type;
	push_instr(ir, &i);
}

void make_addr_local (IR *ir, uint32_t dst, uint32_t var, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_ADDR_LOCAL;
	i.dst = dst;
	i.src1 = var;
	i.data_type = type;
	push_instr(ir, &i);
}

void make_addr_global (IR *ir, uint32_t dst, uint32_t global, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_ADDR_GLOBAL;
	i.dst = dst;
	i.target = global;
	i.data_type = type;
	push_instr(ir, &i);
}

uint32_t make_ld_ptr (IR *ir, uint32_t ptr, TypeId type)
{
	return make_ld_ptr_off(ir, ptr, 0, type);
}

uint32_t make_ld_ptr_off (IR *ir, uint32_t ptr, uint64_t off, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_LD_PTR;
	i.dst = new_reg(ir, type);
	i.src1 = ptr;
	i.imm64 = (int64_t)off;
	i.data_type = type;
	push_instr(ir, &i);
	return i.dst;
}

void make_str_ptr (IR *ir, uint32_t ptr, uint32_t val, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_STR_PTR;
	i.src1 = ptr;
	i.src2 = val;
	i.data_type = type;
	push_instr(ir, &i);
}

static uint32_t fnv_string (const char *data, uint32_t len)
{
	uint32_t h = 2166136261u;

	for (uint32_t i = 0; i < len; i++)
		h = (h ^ (uint8_t)data[i]) * 16777619u;
	h ^= h >> 15;
	return h;
}

static void string_tab_grow (IR *ir, uint32_t new_cap)
{
	uint32_t *tab = arena_alloc(ir->arena, (size_t)new_cap * sizeof(uint32_t));
	memset(tab, 0, (size_t)new_cap * sizeof(uint32_t));

	for (uint32_t i = 0; i < ir->string_count; i++) {
		IRString *s = ir->strings + i;
		uint32_t h = fnv_string(s->data, s->len) & (new_cap - 1);

		while (tab[h]) h = (h + 1) & (new_cap - 1);
		tab[h] = i + 1;
	}

	ir->string_tab = tab;
	ir->string_tab_cap = new_cap;
}

static uint32_t intern_bytes (IR *ir, const char *data, uint32_t len)
{
	if (ir->string_tab_cap == 0 || ir->string_count * 2 >= ir->string_tab_cap) {
		uint32_t new_cap = ir->string_tab_cap ? ir->string_tab_cap << 1 : 16;

		string_tab_grow(ir, new_cap);
	}

	uint32_t cap = ir->string_tab_cap;
	uint32_t h = fnv_string(data, len) & (cap - 1);

	while (ir->string_tab[h]) {
		uint32_t idx = ir->string_tab[h] - 1;
		IRString *s = ir->strings + idx;

		if (s->len == len && !memcmp(s->data, data, len)) return idx;
		h = (h + 1) & (cap - 1);
	}

	IRString string;
	string.data = arena_alloc(ir->arena, (size_t)len + 1);
	memcpy(string.data, data, len);
	string.data[len] = '\0';
	string.len = len;

	uint32_t idx = push_string(ir, string);

	h = fnv_string(data, len) & (ir->string_tab_cap - 1);
	while (ir->string_tab[h]) h = (h + 1) & (ir->string_tab_cap - 1);
	ir->string_tab[h] = idx + 1;
	return idx;
}

uint32_t make_str_bytes (IR *ir, const char *data, uint32_t len, TypeId type)
{
	IRInstr i = blank_instr;

	i.op = IR_STR_LIT;
	i.dst = new_reg(ir, type);
	i.target = intern_bytes(ir, data, len);
	i.data_type = type;
	push_instr(ir, &i);
	return i.dst;
}

uint32_t make_str_lit (IR *ir, ASTNode *n)
{
	IRInstr i = blank_instr;
	i.op = IR_STR_LIT;
	i.dst = new_reg(ir, n->data_type);
	i.target = intern_bytes(ir, n->str, n->len);
	i.data_type = n->data_type;
	push_instr(ir, &i);
	return i.dst;
}

uint32_t make_blob (IR *ir, const uint8_t *data, uint32_t len)
{
	IRInstr i = blank_instr;
	IRString string;

	string.data = arena_alloc(ir->arena, (size_t)len + 1);
	memcpy(string.data, data, len);
	string.data[len] = '\0';
	string.len = len;

	i.op = IR_STR_LIT;
	i.dst = new_reg(ir, type_ptr_to(TYPE_u8));
	i.target = push_string(ir, string);
	i.data_type = ir->reg_types[i.dst];
	push_instr(ir, &i);
	return i.dst;
}

uint32_t make_call (IR *ir, uint32_t idx, uint16_t argc, TypeId ret_type)
{
	IRInstr i = blank_instr;
	i.op = IR_CALL;
	i.dst = ret_type == TYPE_VOID ? NO_REG : new_reg(ir, ret_type);
	i.target = idx;
	i.argc = argc;
	i.data_type = ret_type;
	push_instr(ir, &i);
	return i.dst;
}

uint32_t make_call_ind (IR *ir, uint32_t callee, TypeId sig, uint16_t argc, TypeId ret_type)
{
	IRInstr i = blank_instr;
	i.op = IR_CALL_IND;
	i.dst = ret_type == TYPE_VOID ? NO_REG : new_reg(ir, ret_type);
	i.src1 = callee;
	i.target = sig;
	i.argc = argc;
	i.data_type = ret_type;
	push_instr(ir, &i);
	return i.dst;
}

uint32_t make_fn_addr (IR *ir, uint32_t fn_idx, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_FN_ADDR;
	i.dst = new_reg(ir, type);
	i.target = fn_idx;
	i.data_type = type;
	push_instr(ir, &i);
	return i.dst;
}

void make_move (IR *ir, uint32_t dst, uint32_t src, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_MOVE;
	i.dst = dst;
	i.src1 = src;
	i.data_type = type;
	push_instr(ir, &i);
}

uint32_t make_op (IR *ir, uint8_t op, uint32_t a, uint32_t b, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = op;
	i.dst = new_reg(ir, result_type(op, type));
	i.src1 = a;
	i.src2 = b;
	i.data_type = type;
	push_instr(ir, &i);
	return i.dst;
}

void make_jump (IR *ir, uint8_t op, uint32_t cond, uint32_t label)
{
	IRInstr i = blank_instr;
	i.op = op;
	i.src1 = cond;
	i.target = label;
	push_instr(ir, &i);
}

void make_jump_table (IR *ir, uint32_t idx, const uint32_t *labels, uint32_t count)
{
	IRInstr i = blank_instr;
	uint32_t id = ir->jtable_count++;

	if (id >= ir->jtable_cap) {
		uint32_t old = ir->jtable_cap;
		ir->jtable_cap <<= 1;
		ir->jtables = arena_realloc(ir->arena, ir->jtables,
				old * sizeof(IRJumpTable), ir->jtable_cap * sizeof(IRJumpTable));
	}
	ir->jtables[id].count = count;
	ir->jtables[id].labels = arena_alloc(ir->arena, sizeof(uint32_t) * (count ? count : 1));
	for (uint32_t k = 0; k < count; k++) ir->jtables[id].labels[k] = labels[k];

	i.op = IR_JMP_TBL;
	i.src1 = idx;
	i.target = id;
	push_instr(ir, &i);
}

void make_label (IR *ir, uint32_t label)
{
	IRInstr i = blank_instr;
	i.op = IR_LABEL;
	i.target = label;
	push_instr(ir, &i);
}

void make_ret (IR *ir, uint32_t val, TypeId type)
{
	IRInstr i = blank_instr;
	i.op = IR_RET;
	i.src1 = val;
	i.data_type = type;
	push_instr(ir, &i);
}

void make_ret2 (IR *ir, uint32_t lo, uint32_t hi, TypeId type)
{
	IRInstr i = blank_instr;

	i.op = IR_RET;
	i.src1 = lo;
	i.src2 = hi;
	i.data_type = type;
	push_instr(ir, &i);
}

uint32_t make_rethi (IR *ir)
{
	IRInstr i = blank_instr;

	i.op = IR_RETHI;
	i.dst = new_reg(ir, TYPE_u64);
	i.data_type = TYPE_u64;
	push_instr(ir, &i);
	return i.dst;
}

void make_select (IR *ir, IRInstr *instr)
{
	instr->op = IR_SELECT;
	push_instr(ir, instr);
}
