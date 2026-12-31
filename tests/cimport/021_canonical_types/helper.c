#include <stddef.h>
#include "b.h"

int fa (E e, Point *p, Stream st)
{
	return e == VAL_A && p && p->x == 4 && p->y == 5 && st == NULL;
}

int fb (E e, Point *p, Stream st)
{
	return e == VAL_A && p && p->x == 4 && p->y == 5 && st == NULL;
}

int fv (void *p)
{
	return p == NULL;
}

int fb_void (void *p)
{
	return p == NULL;
}
