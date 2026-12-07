#ifndef DESTROY_H
#define DESTROY_H

#include "ir/ir.h"
#include "sema/sema.h"

typedef struct Destroyer {
	IR *ir;
	Sema *sema;
} Destroyer;

void init_destroyer (Destroyer *d, IR *ir, Sema *sema);
void clean_defer (Destroyer *d);
void run_destroyer (Destroyer *d);
void dump_destroy (IR *ir, Sema *sema);

#endif