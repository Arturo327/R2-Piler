#include "include/hovl.h"

int main ()
{
	C c;

	if (c.get() != 0) return 1;
	if (c.get(5) != 5) return 2;
	return 0;
}