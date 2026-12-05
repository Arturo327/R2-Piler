#include <string.h>

#include "cimport/internal.h"

uint32_t cimp_hash (const char *s, uint16_t len)
{
	uint32_t h = 2166136261u;

	for (uint16_t i = 0; i < len; i++) {
		h ^= (unsigned char)s[i];
		h *= 16777619u;
	}
	return h;
}

static CStrSlot *map_slot (CStrMap *m, const char *key, uint16_t len)
{
	uint32_t mask = m->cap - 1;
	uint32_t at = cimp_hash(key, len) & mask;

	for (;;) {
		CStrSlot *s = m->slots + at;

		if (!s->key || (s->len == len && memcmp(s->key, key, len) == 0))
			return s;
		at = (at + 1) & mask;
	}
}

static void map_put_raw (CStrMap *m, const char *key, uint16_t len, uint32_t value)
{
	CStrSlot *s = map_slot(m, key, len);

	if (!s->key) m->used++;
	s->key = key;
	s->len = len;
	s->value = value;
}

void cimp_map_init (CStrMap *m, Arena *a)
{
	m->cap = 64;
	m->used = 0;
	m->slots = arena_alloc(a, sizeof(CStrSlot) * m->cap);
	memset(m->slots, 0, sizeof(CStrSlot) * m->cap);
}

int cimp_map_get (const CStrMap *m, const char *key, uint16_t len, uint32_t *value)
{
	CStrMap map = *m;
	CStrSlot *s;

	if (!m->cap) return 0;
	s = map_slot(&map, key, len);
	if (!s->key) return 0;
	if (value) *value = s->value;
	return 1;
}

void cimp_map_put (CStrMap *m, Arena *a, const char *key, uint16_t len, uint32_t value)
{
	if (!m->cap) cimp_map_init(m, a);
	if ((m->used + 1) * 10 > m->cap * 7) {
		CStrSlot *old = m->slots;
		uint32_t old_cap = m->cap;

		m->cap <<= 1;
		m->slots = arena_alloc(a, sizeof(CStrSlot) * m->cap);
		memset(m->slots, 0, sizeof(CStrSlot) * m->cap);
		m->used = 0;
		for (uint32_t i = 0; i < old_cap; i++)
			if (old[i].key) map_put_raw(m, old[i].key, old[i].len, old[i].value);
	}
	map_put_raw(m, key, len, value);
}