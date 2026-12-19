#include "destroy/analysis.h"

static uint32_t slot_hash (uint32_t key, uint32_t cap)
{
	return (key * 2654435761u) & (cap - 1);
}

static SlotMapEntry *slot_entry (FnState *st, SlotMap *m, uint32_t key);

static void slot_rehash (FnState *st, SlotMap *m, uint32_t new_cap)
{
	SlotMapEntry *old = m->tab;
	uint32_t old_cap = m->cap;

	m->tab = alloc_bytes(st->ir, sizeof(SlotMapEntry) * new_cap);
	m->cap = new_cap;
	m->n = 0;
	for (uint32_t i = 0; i < old_cap; i++)
		if (old[i].key) {
			SlotMapEntry *to = slot_entry(st, m, old[i].key - 1);

			to->vals = old[i].vals;
			to->cap = old[i].cap;
		}
}

static SlotMapEntry *slot_entry (FnState *st, SlotMap *m, uint32_t key)
{
	uint32_t at;

	if (!m->cap || (m->n + 1) * 2 > m->cap)
		slot_rehash(st, m, m->cap ? m->cap * 2 : 16);
	at = slot_hash(key, m->cap);
	while (m->tab[at].key) {
		if (m->tab[at].key == key + 1) return m->tab + at;
		at = (at + 1) & (m->cap - 1);
	}
	m->tab[at].key = key + 1;
	m->tab[at].vals = NULL;
	m->tab[at].cap = 0;
	m->n++;
	return m->tab + at;
}

int32_t slotmap_get (SlotMap *m, uint32_t key, uint32_t slot)
{
	uint32_t at;

	if (!m->cap) return -1;
	at = slot_hash(key, m->cap);
	while (m->tab[at].key) {
		if (m->tab[at].key == key + 1)
			return slot < m->tab[at].cap ? m->tab[at].vals[slot] : -1;
		at = (at + 1) & (m->cap - 1);
	}
	return -1;
}

void slotmap_set (FnState *st, SlotMap *m, uint32_t key, uint32_t slot, int32_t val)
{
	SlotMapEntry *e = slot_entry(st, m, key);
	uint32_t new_cap;
	int32_t *grown;

	if (slot < e->cap) {
		e->vals[slot] = val;
		return;
	}
	new_cap = e->cap ? e->cap * 2 : 4;
	if (new_cap <= slot) new_cap = slot + 1;
	grown = alloc_minus1(st->ir, new_cap);
	if (e->vals) memcpy(grown, e->vals, sizeof(int32_t) * e->cap);
	e->vals = grown;
	e->cap = new_cap;
	e->vals[slot] = val;
}
