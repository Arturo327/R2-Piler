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

int imports_reexport_module (Sema *s, ImportModule *m, const char *name,
		uint16_t len, uint32_t *origin)
{
	for (uint32_t i = 0; i < m->reexport_count; i++) {
		Reexport *e = m->reexports + i;

		if (e->len != len || memcmp(e->name, name, len)) continue;
		*origin = import_find_module(s, e->origin, e->origin_len);
		if (*origin != NO_MODULE) return 1;
	}
	return 0;
}

ImportedDecl *import_find_reexport (Sema *s, ImportModule *m, const char *name,
		uint16_t len, uint32_t *origin)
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
		ImportedDecl *decl = import_find_item(s->modules + mod,
				name + sep + 2, mlen);

		if (decl) return decl;
		uint32_t origin;

		return import_find_reexport(s, s->modules + mod,
				name + sep + 2, mlen, &origin);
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
	uint32_t sym = symtab_find(&s->table, (char *)name, len);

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

TypeId sema_lookup_type (Sema *s, const char *name, uint16_t len, int in_import)
{
	TypeId id = find_type(name, len);
	uint32_t tsym = symtab_find(&s->table, (char *)name, len);

	if (tsym != NO_SYMBOL && !in_import) {
		uint32_t src = s->table.symbols[tsym].decl;

		if (src != NO_NODE && (s->ast->nodes[src].flags & NODE_FLAG_EXPORT)
				&& (s->ast->nodes[src].flags & NODE_FLAG_IMPORTED))
			id = TYPE_ERROR;
	}
	if (id != TYPE_ERROR) return id;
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
		error_report(s->err, ERR_ERROR, loc,
				"'%.*s' conflicts with the name imported from module '%.*s'",
				(int)b->len, b->name, (int)m->name_len, m->name);
	}
}
