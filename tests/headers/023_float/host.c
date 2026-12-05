#include <stddef.h>
#include "include/fnum.h"

int main (void)
{
	if (scale(1.25) != 2.5) return 1;
	if (half(5.0f) != 2.5f) return 2;
	if (g != 3.25) return 3;
	if (sizeof(F) != 16 || offsetof(F, x) != 0 || offsetof(F, y) != 8) return 4;
	return 0;
}
