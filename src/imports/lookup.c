#include <string.h>

#include "imports/internal.h"
#include "sema/common.h"

static int alias_match (Sema *s, const char *name, uint16_t len, uint32_t *module)
{
	if (!s->alias_index.cap) return 0;
	uint32_t hash = import_root_hash(name, len, ':');
	uint32_t at = import_index_start(&s->alias_index, hash);

	while (import_index_live(&s->alias_index, at)) {
		ImportAlias *a = s->aliases + import_index_entry(&s->alias_index, at);
		uint16_t p = 0;
		uint16_t k = 0;

		while (p < len && k < a->len) {
			int sep = name[p] == ':' && p + 1 < len && name[p + 1] == ':';

			if (sep && a->name[k] != '/') break;
			if (sep) {
				p += 2;
				k++;
				continue;
			}
			if (name[p] != a->name[k]) break;
			p++;
			k++;
		}
		if (p == len && k == a->len) {
			*module = a->module;
			return 1;
		}
		at = import_index_next(&s->alias_index, at);
	}
	return 0;
}

static int binding_find (Sema *s, const char *name, uint16_t len)
{
	if (!s->binding_index.cap) return -1;
	uint32_t hash = import_name_hash(name, len);
	uint32_t at = import_index_start(&s->binding_index, hash);

	while (import_index_live(&s->binding_index, at)) {
		uint32_t i = import_index_entry(&s->binding_index, at);

		if (s->bindings[i].len == len
				&& memcmp(s->bindings[i].name, name, len) == 0) return (int)i;
		at = import_index_next(&s->binding_index, at);
	}
	return -1;
}

static ImportedDecl *origin_scan_module (Sema *s, ImportModule *m, const char *name, uint16_t len, int want_type)
{
	for (uint16_t i = 0; i < m->item_count; i++) {
		ImportedDecl *it = m->items + i;

		if (len != it->len || memcmp(name, it->name, len) != 0) continue;
		if (want_type) {
			ASTNode *n = s->ast->nodes + it->node;
			if (n->sym == NO_SYMBOL) continue;
			Symbol *sy = s->table.symbols + n->sym;
			if (sy->kind != SYMBOL_TYPE && sy->kind != SYMBOL_ENUM) continue;
		}
		return it;
	}
	return NULL;
}

static uint32_t origin_alias_module (Sema *s, ImportModule *om, const char *alias, uint16_t alen)
{
	for (uint16_t i = 0; i < om->alias_reexport_count; i++) {
		Reexport *e = om->alias_reexports + i;

		if (e->len != alen || memcmp(e->name, alias, alen)) continue;
		for (uint32_t o = 0; o < s->module_count; o++) {
			ImportModule *mod = s->modules + o;

			if (mod->name_len == e->origin_len
					&& memcmp(mod->name, e->origin, e->origin_len) == 0)
				return o;
		}
	}
	return NO_MODULE;
}

static ImportedDecl *imports_origin_qualified (Sema *s, ImportModule *m, const char *name, uint16_t len, int want_type)
{
	uint16_t sep = 0;

	for (uint16_t i = 0; i + 1 < len; i++)
		if (name[i] == ':' && name[i + 1] == ':') sep = i;
	if (!sep || sep + 2 >= len) return NULL;
	uint32_t target = origin_alias_module(s, m, name, sep);

	if (target == NO_MODULE) return NULL;
	ImportModule *tm = s->modules + target;
	const char *base = name + sep + 2;
	uint16_t blen = (uint16_t)(len - sep - 2);
	ImportedDecl *hit = NULL;

	for (uint16_t i = 0; i < tm->item_count; i++) {
		ImportedDecl *it = tm->items + i;

		if (it->hidden) continue;
		if (it->len != blen || memcmp(base, it->name, blen) != 0) continue;
		if (want_type) {
			ASTNode *n = s->ast->nodes + it->node;
			if (n->sym == NO_SYMBOL) continue;
			Symbol *sy = s->table.symbols + n->sym;
			if (sy->kind != SYMBOL_TYPE && sy->kind != SYMBOL_ENUM) continue;
		}
		hit = it;
		break;
	}
	return hit;
}

static ImportedDecl *imports_origin_find (Sema *s, const char *name, uint16_t len, int want_type)
{
	if (s->tmpl_origin_mod == NO_MODULE_ID) return NULL;
	ImportModule *m = s->modules + s->tmpl_origin_mod;
	ImportedDecl *hit = origin_scan_module(s, m, name, len, want_type);

	if (hit) return hit;
	hit = imports_origin_qualified(s, m, name, len, want_type);
	if (hit) return hit;
	for (uint16_t i = 0; i < m->reexport_count; i++) {
		Reexport *re = m->reexports + i;

		if (re->len != len || memcmp(name, re->name, len) != 0) continue;
		for (uint32_t o = 0; o < s->module_count; o++) {
			ImportModule *om = s->modules + o;

			if (om->name_len != re->origin_len
					|| memcmp(om->name, re->origin, om->name_len) != 0)
				continue;
			hit = origin_scan_module(s, om, name, len, want_type);
			if (hit) return hit;
		}
	}
	return NULL;
}

int imports_reexport_module (Sema *s, ImportModule *m, const char *name, uint16_t len, uint32_t *origin)
{
	for (uint32_t i = 0; i < m->reexport_count; i++) {
		Reexport *e = m->reexports + i;

		if (e->len != len || memcmp(e->name, name, len)) continue;
		*origin = import_find_module(s, e->origin, e->origin_len);
		if (*origin != NO_MODULE) return 1;
	}
	return 0;
}

static inline ImportedDecl *import_find_reexport (Sema *s, ImportModule *m, const char *name, uint16_t len, uint32_t *origin)
{
	if (!imports_reexport_module(s, m, name, len, origin)) return NULL;
	return import_find_item(s->modules + *origin, name, len);
}

ImportedDecl *imports_lookup (Sema *s, const char *name, uint16_t len)
{
	uint16_t sep = 0;

	for (uint16_t i = 0; i + 1 < len; i++)
		if (name[i] == ':' && name[i + 1] == ':') sep = i;
	if (sep && sep + 1 < len) {
		uint32_t mod;
		uint16_t mlen = (uint16_t)(len - sep - 2);

		if (!sep || !mlen) return NULL;
		if (!alias_match(s, name, sep, &mod)) return NULL;
		ImportedDecl *decl = import_find_item(s->modules + mod, name + sep + 2, mlen);

		if (decl) return decl;
		uint32_t origin;

		return import_find_reexport(s, s->modules + mod, name + sep + 2, mlen, &origin);
	}
	int idx = binding_find(s, name, len);

	return idx < 0 ? NULL : s->bindings[idx].item;
}

int imports_qualified_module (Sema *s, const char *name, uint16_t len, uint32_t *mod, uint16_t *sep)
{
	uint16_t at = 0;

	for (uint16_t i = 0; i + 1 < len; i++)
		if (name[i] == ':' && name[i + 1] == ':') at = i;
	if (!at || at + 2 >= len) return 0;
	if (!alias_match(s, name, at, mod)) return 0;
	*sep = at;
	return 1;
}

int imports_bound_item (Sema *s, const char *name, uint16_t len, uint32_t *mod, ImportedDecl **item)
{
	int idx = binding_find(s, name, len);

	if (idx < 0) return 0;
	*mod = s->bindings[idx].module;
	*item = s->bindings[idx].item;
	return 1;
}

uint32_t sema_lookup (Sema *s, const char *name, uint16_t len)
{
	uint32_t sym = sema_find_symbol(s, (char *)name, len);

	if (s->tmpl_origin_mod != NO_MODULE_ID) {
		if (sym != NO_SYMBOL && s->table.symbols[sym].depth > 0) return sym;
		ImportedDecl *origin = imports_origin_find(s, name, len, 0);
		if (origin) return s->ast->nodes[origin->node].sym;
	}
	if (sym != NO_SYMBOL) {
		uint32_t src = s->table.symbols[sym].decl;
		if (src == NO_NODE || s->in_imported
				|| !(s->ast->nodes[src].flags & NODE_FLAG_IMPORTED))
			return sym;
	}
	ImportedDecl *decl = imports_lookup(s, name, len);
	if (!decl) return NO_SYMBOL;
	return s->ast->nodes[decl->node].sym;
}

static TypeId lookup_origin_type (Sema *s, const char *name, uint16_t len, int *found)
{
	*found = 0;
	if (s->tmpl_origin_mod == NO_MODULE_ID) return TYPE_ERROR;
	ImportedDecl *origin = imports_origin_find(s, name, len, 1);

	if (!origin) return TYPE_ERROR;
	uint32_t osym = s->ast->nodes[origin->node].sym;

	if (osym == NO_SYMBOL) return TYPE_ERROR;
	*found = 1;
	TypeId ot = s->table.symbols[osym].type;

	if (ot != TYPE_ERROR) types[ot].used = 1;
	return ot;
}

TypeId sema_lookup_type (Sema *s, const char *name, uint16_t len, int in_import)
{
	int found = 0;
	TypeId origin = lookup_origin_type(s, name, len, &found);

	if (found) return origin;
	TypeId id = find_type(name, len);
	uint32_t tsym = sema_find_symbol(s, (char *)name, len);
	int blocked = 0;

	if (tsym != NO_SYMBOL && !in_import) {
		uint32_t src = s->table.symbols[tsym].decl;

		if (src != NO_NODE && (s->ast->nodes[src].flags & NODE_FLAG_EXPORT)
				&& (s->ast->nodes[src].flags & NODE_FLAG_IMPORTED))
			blocked = 1;
	}
	if (id != TYPE_ERROR && !blocked) return id;
	if (!blocked && tsym != NO_SYMBOL) {
		Symbol *ts = &s->table.symbols[tsym];

		if ((ts->kind == SYMBOL_TYPE || ts->kind == SYMBOL_ENUM)
				&& ts->type != TYPE_ERROR) {
			types[ts->type].used = 1;
			return ts->type;
		}
	}
	ImportedDecl *decl = imports_lookup(s, name, len);

	if (!decl) return TYPE_ERROR;
	uint32_t sym = s->ast->nodes[decl->node].sym;

	if (sym == NO_SYMBOL) return TYPE_ERROR;
	Symbol *sy = &s->table.symbols[sym];

	if (sy->kind != SYMBOL_TYPE && sy->kind != SYMBOL_ENUM) return TYPE_ERROR;
	types[sy->type].used = 1;
	return sy->type;
}

void imports_check_collisions (Sema *s)
{
	for (uint32_t i = 0; i < s->binding_count; i++) {
		ImportBinding *b = s->bindings + i;
		uint32_t sym = symtab_find(&s->table, (char *)b->name, b->len);
		ImportModule *m = s->modules + b->module;

		if (sym == NO_SYMBOL) continue;
		Symbol *found = &s->table.symbols[sym];

		if (found->decl != NO_NODE
				&& (s->ast->nodes[found->decl].flags & NODE_FLAG_IMPORTED))
			continue;
		ErrorLoc loc = { found->line, found->col, found->len };

		if (found->decl != NO_NODE)
			loc = node_loc(&s->ast->nodes[found->decl]);
		error_report(s->err, ERR_ERROR, loc, "'%.*s' conflicts with the name imported from module '%.*s'", (int)b->len, b->name, (int)m->name_len, m->name);
	}
}
