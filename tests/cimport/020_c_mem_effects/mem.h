#ifndef MEM_H
#define MEM_H

void *malloc (unsigned long n);
void free (void *p);
int alloc_count (void);
int free_count (void);

#endif
