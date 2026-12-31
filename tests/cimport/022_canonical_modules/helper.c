#include <stddef.h>
#include "b.h"

int c1fn (Mode m, Scale *s, Handle h)
{
	return m == MODE_A && s && s->v == 9 && h == NULL;
}

int c2fn (Mode m, Scale *s, Handle h)
{
	return m == MODE_A && s && s->v == 9 && h == NULL;
}
