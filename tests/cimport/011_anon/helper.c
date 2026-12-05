#include "anon.h"

#include <stddef.h>

_Static_assert(sizeof(struct Tagged) == 12, "Tagged size");
_Static_assert(offsetof(struct Tagged, i) == 4, "Tagged.i offset");
_Static_assert(offsetof(struct Tagged, lo) == 8, "Tagged.lo offset");

int base (void) { return 0; }