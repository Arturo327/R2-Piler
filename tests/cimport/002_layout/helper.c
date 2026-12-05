#include "layout.h"

#include <stddef.h>

_Static_assert(sizeof(Point) == 8, "Point size");
_Static_assert(sizeof(Value) == 8, "Value size");
_Static_assert(sizeof(struct Mixed) == 12, "Mixed size");
_Static_assert(offsetof(struct Mixed, b) == 4, "Mixed.b offset");
_Static_assert(sizeof(struct Pair) == 16, "Pair size");
_Static_assert(sizeof(struct HasDouble) == 16, "HasDouble size");
_Static_assert(offsetof(struct HasDouble, i) == 8, "HasDouble.i offset");

int base (void) { return 0; }