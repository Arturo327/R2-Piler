#include "mem.h"

extern void *__libc_malloc (unsigned long n);
extern void __libc_free (void *p);

static int n_alloc;
static int n_free;

void *malloc (unsigned long n)
{
	n_alloc++;
	return __libc_malloc(n);
}

void free (void *p)
{
	if (p) n_free++;
	__libc_free(p);
}

int alloc_count (void) { return n_alloc; }
int free_count (void) { return n_free; }
