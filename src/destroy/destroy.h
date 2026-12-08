#ifndef DESTROY_H
#define DESTROY_H

#include "ir/ir.h"
#include "sema/sema.h"

typedef enum {
	IDENT_HEAP = 0,
	IDENT_STACK
} IdentKind;

typedef struct Ident {
	uint32_t fn;
	uint32_t birth;
	uint32_t last_use;
	uint32_t destroy_sym;
	uint32_t root;

	uint8_t kind;
	uint8_t needs_free;
	uint8_t inited;
	uint8_t dropped;
	uint8_t escaped;
	uint8_t released;
} Ident;

/* One `destroy`/`free` site. `point` is the function-relative instruction
 * index; `before` says whether the call goes before or after it. `cell` marks
 * a handle stored in a local descriptor (slice data pointer at `off`), whose
 * value is reloaded from `reg` instead of read from a register. */
typedef struct Insertion {
	uint32_t fn;
	uint32_t point;
	uint32_t ident;
	uint32_t reg;
	uint32_t birth;
	int64_t off;

	uint8_t before;
	uint8_t cell;
} Insertion;

typedef struct Destroyer {
	IR *ir;
	Sema *sema;
	Ident *idents;
	uint32_t ident_count;
	uint32_t ident_cap;
	Insertion *inserts;
	uint32_t insert_count;
	uint32_t insert_cap;
	uint32_t free_fn;
} Destroyer;

static inline int ident_free (const Ident *id)
{
	return id->needs_free && !id->escaped && !id->released;
}

static inline int ident_destroy (const Ident *id)
{
	return id->inited && id->destroy_sym != NO_SYMBOL
			&& !id->dropped && !id->escaped && !id->released;
}

void init_destroyer (Destroyer *d, IR *ir, Sema *sema);
void clean_defer (Destroyer *d);
void run_destroyer (Destroyer *d);
void dump_destroy (Destroyer *d);

void compute_effects (Destroyer *d);
void analyze_all (Destroyer *d);
void insert_destroyers (Destroyer *d);

#endif