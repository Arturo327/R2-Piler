#include <stdarg.h>
#include "float.h"

int ok (int x) { return x + 1; }

double scale (double x) { return x * 2.0; }

float pair_sum (const Pair *p) { return p->x + (float)p->y; }


int check_f64 (const char *tag, ...)
{
	va_list ap;
	double v;

	(void)tag;
	va_start(ap, tag);
	v = va_arg(ap, double);
	va_end(ap);
	return v == 2.5;
}
