#include "util/strbuf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imports/imports.h"
#include "sema/sema.h"

#define SB_STACK_BUF 256

static void sb_reserve (char **code, size_t *len, size_t *cap, size_t need)
{
	if (*len + need + 1 <= *cap) return;
	size_t next = *cap ? *cap : 64;

	while (*len + need + 1 > next) next <<= 1;
	char *grown = realloc(*code, next);

	if (!grown) {
		fprintf(stderr, "Not enough memory\n");
		exit(1);
	}
	*code = grown;
	*cap = next;
}

void sb_vprintf (char **code, size_t *len, size_t *cap, const char *fmt, va_list ap)
{
	char tmp[SB_STACK_BUF];
	va_list copy;

	va_copy(copy, ap);
	int need = vsnprintf(tmp, sizeof(tmp), fmt, copy);
	va_end(copy);
	if (need < 0) return;
	sb_reserve(code, len, cap, (size_t)need);
	if ((size_t)need < sizeof(tmp))
		memcpy(*code + *len, tmp, (size_t)need + 1);
	else vsnprintf(*code + *len, (size_t)need + 1, fmt, ap);
	*len += (size_t)need;
}

void sb_printf (char **code, size_t *len, size_t *cap, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	sb_vprintf(code, len, cap, fmt, ap);
	va_end(ap);
}

void sb_indent (char **code, size_t *len, size_t *cap, int depth)
{
	if (depth <= 0) return;
	sb_reserve(code, len, cap, (size_t)depth);
	memset(*code + *len, '\t', (size_t)depth);
	*len += (size_t)depth;
	(*code)[*len] = '\0';
}

void sb_print_meta (char **code, size_t *len, size_t *cap, const struct Sema *s, int blank)
{
	sb_printf(code, len, cap, "// depends:");
	for (uint16_t i = 0; i < s->dep_count; i++)
		sb_printf(code, len, cap, "%s%.*s", i ? ", " : " ",
				(int)s->dep_lens[i], s->deps[i]);
	sb_printf(code, len, cap, "\n// total_imports:");
	int first = 1;
	for (uint32_t i = 0; i < s->module_count; i++) {
		const ImportModule *m = s->modules + i;

		sb_printf(code, len, cap, "%s%.*s", first ? " " : ", ",
				(int)m->name_len, m->name);
		first = 0;
	}
	sb_printf(code, len, cap, blank ? "\n\n" : "\n");
}
