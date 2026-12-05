#include "include/hvo.h"

int main ()
{
	V a, b (4), c = a + b, d = a + 10;

	return (int)(c.v + d.v);
}
