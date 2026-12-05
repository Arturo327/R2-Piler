#include "api.h"

#include <stdarg.h>

int apply (int (*cb) (int), int v) { return cb(v); }

int apply2 (int (*cb) (int, int), int a, int b) { return cb(a, b); }

int sum (int n, ...)
{
	va_list ap;
	int total = 0;

	va_start(ap, n);
	for (int i = 0; i < n; i++) total += va_arg(ap, int);
	va_end(ap);
	return total;
}