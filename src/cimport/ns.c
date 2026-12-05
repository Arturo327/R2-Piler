#include <string.h>

#include "cimport/internal.h"

char *cimp_copy (Arena *a, const char *s, uint16_t len)
{
	char *out = arena_alloc(a, (size_t)len + 1);

	if (len) memcpy(out, s, len);
	out[len] = '\0';
	return out;
}

uint32_t cimp_ns_find (CImport *ci, const char *name, uint16_t len)
{
	for (uint32_t i = 0; i < ci->ns_count; i++)
		if (ci->namespaces[i].name_len == len
				&& memcmp(ci->namespaces[i].name, name, len) == 0)
			return i;
	return CIMP_NO_NS;
}

uint32_t cimp_ns_of_node (CImport *ci, uint32_t node)
{
	if (node == NO_NODE) return CIMP_NO_NS;
	for (uint32_t i = 0; i < ci->ns_count; i++)
		for (uint32_t k = 0; k < ci->namespaces[i].node_count; k++)
			if (ci->namespaces[i].nodes[k] == node) return i;
	return CIMP_NO_NS;
}

const char *cimp_ns_spelling (CImport *ci, uint32_t node, uint16_t *len)
{
	if (node == NO_NODE) return NULL;
	for (uint32_t i = 0; i < ci->ns_count; i++) {
		CImportNamespace *ns = ci->namespaces + i;

		for (uint32_t k = 0; k < ns->name_count; k++)
			if (ns->names[k].node == node) {
				*len = ns->names[k].len;
				return ns->names[k].spell;
			}
	}
	return NULL;
}

uint32_t cimp_ns_new (CImport *ci, Arena *a, const char *name, uint16_t len)
{
	if (ci->ns_count >= ci->ns_cap) {
		uint32_t old = ci->ns_cap;

		ci->ns_cap = old ? old << 1 : 4;
		ci->namespaces = arena_realloc(a, ci->namespaces,
				sizeof(CImportNamespace) * old,
				sizeof(CImportNamespace) * ci->ns_cap);
	}
	uint32_t idx = ci->ns_count++;
	CImportNamespace *ns = ci->namespaces + idx;

	memset(ns, 0, sizeof(*ns));
	ns->name = cimp_copy(a, name, len);
	ns->name_len = len;
	ns->module = CIMP_NO_NS;
	return idx;
}
