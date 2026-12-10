#include "util/paths.h"

#include <limits.h>
#include <string.h>
#include <unistd.h>

static char *copy_path (Arena *a, const char *s)
{
	size_t len = strlen(s);
	char *out = arena_alloc(a, len + 1);

	memcpy(out, s, len + 1);
	return out;
}

char *relative_source_path (Arena *a, const char *source, const char *canon)
{
	char cwd[PATH_MAX];

	if (source[0] != '/') return copy_path(a, source);
	if (!getcwd(cwd, sizeof(cwd))) return copy_path(a, canon);
	size_t clen = strlen(cwd);

	if (strncmp(source, cwd, clen) != 0) return copy_path(a, canon);
	if (source[clen] != '/') return copy_path(a, canon);
	return copy_path(a, source + clen + 1);
}

int valid_module_name (const char *name, size_t len)
{
	size_t seg = 0;

	if (!len) return 0;
	for (size_t i = 0; i <= len; i++) {
		if (i < len && name[i] != '/') {
			unsigned char c = (unsigned char)name[i];

			if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
					|| (c >= '0' && c <= '9') || c == '_' || c == '-'))
				return 0;
			continue;
		}
		size_t n = i - seg;

		if (!n || (n == 1 && name[seg] == '.')
				|| (n == 2 && name[seg] == '.' && name[seg + 1] == '.')) return 0;
		seg = i + 1;
	}
	return 1;
}