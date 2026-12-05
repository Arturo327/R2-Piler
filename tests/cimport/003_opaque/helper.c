#include "bits.h"

#include <stdlib.h>

_Static_assert(sizeof(struct Flags) == 4, "Flags size");

struct Flags *make_flags (unsigned v)
{
	struct Flags *f = malloc(sizeof(*f));

	f->a = v & 7;
	f->b = v >> 3;
	return f;
}

unsigned read_flags (struct Flags *f) { return f->a | (f->b << 3); }