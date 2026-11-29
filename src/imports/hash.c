#include <string.h>

#include "imports/internal.h"

#define INDEX_MIN_CAP 16u

struct IndexEntry {
	uint32_t hash;
	uint32_t idx_plus1;
};

uint32_t import_name_hash (const char *name, uint16_t len)
{
	uint32_t h = 2166136261u;

	for (uint16_t i = 0; i < len; i++)
		h = (h ^ (uint8_t)name[i]) * 16777619u;
	h ^= h >> 15;
	return h;
}

uint32_t import_root_hash (const char *name, uint16_t len, char sep)
{
	uint16_t n = 0;

	while (n < len && name[n] != sep) n++;
	return import_name_hash(name, n);
}

static void index_insert (NameIndex *ix, uint32_t hash, uint32_t idx)
{
	uint32_t at = hash & (ix->cap - 1);

	while (ix->entries[at].idx_plus1) {
		if (ix->entries[at].hash == hash
				&& ix->entries[at].idx_plus1 == idx + 1) return;
		at = (at + 1) & (ix->cap - 1);
	}
	ix->entries[at].hash = hash;
	ix->entries[at].idx_plus1 = idx + 1;
}

static void index_grow (NameIndex *ix, Arena *a, uint32_t cap)
{
	IndexEntry *old = ix->entries;
	uint32_t old_cap = ix->cap;
	IndexEntry *entries = arena_alloc(a, (size_t)cap * sizeof(*entries));

	memset(entries, 0, (size_t)cap * sizeof(*entries));
	ix->entries = entries;
	ix->cap = cap;
	for (uint32_t i = 0; i < old_cap; i++)
		if (old[i].idx_plus1)
			index_insert(ix, old[i].hash, old[i].idx_plus1 - 1);
}

void import_index_add (NameIndex *ix, Arena *a, uint32_t hash, uint32_t idx)
{
	if (!ix->cap) index_grow(ix, a, INDEX_MIN_CAP);
	else if ((ix->used + 1) * 10u >= ix->cap * 7u)
		index_grow(ix, a, ix->cap << 1);
	index_insert(ix, hash, idx);
	ix->used++;
}

uint32_t import_index_start (const NameIndex *ix, uint32_t hash)
{
	return hash & (ix->cap - 1);
}

uint32_t import_index_next (const NameIndex *ix, uint32_t at)
{
	return (at + 1) & (ix->cap - 1);
}

uint32_t import_index_entry (const NameIndex *ix, uint32_t at)
{
	return ix->entries[at].idx_plus1 - 1;
}

int import_index_live (const NameIndex *ix, uint32_t at)
{
	return ix->entries[at].idx_plus1 != 0;
}
