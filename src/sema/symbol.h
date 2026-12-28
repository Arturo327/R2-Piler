#ifndef SYMBOL_H
#define SYMBOL_H

#include "arena/arena.h"
#include "type.h"
#include <stdint.h>

#define NO_SYMBOL 0xFFFFFFFF
#define NO_MODULE_ID 0xFFFFFFFFu

typedef enum {
	SYMBOL_FN = 0,
	SYMBOL_VAR,
	SYMBOL_PARAM,
	SYMBOL_ENUM,
	SYMBOL_TYPE
} SymKind;

typedef enum {
	INIT_PENDING = 0,
	INIT_CHECKING = 1,
	INIT_DONE = 2
} InitState;

typedef struct Symbol {
	char *name;
	const char *link;
	
	uint32_t depth;
	uint32_t decl;
	uint32_t ir_id;
	uint32_t *ir_dims;
	uint32_t next;
	uint32_t write_node;
	uint32_t owner;
	uint32_t agg_slots;
	uint64_t agg_written;

	uint16_t line;
	uint16_t col;
	uint16_t len;

	uint8_t kind;
	TypeId type;
	TypeId fn_type;

	uint8_t assigned : 1;
	uint8_t addressed : 1;
	uint8_t read : 1;
	uint8_t null_known : 1;
	uint8_t pending_write : 1;
	uint8_t is_static : 1;
	uint8_t state : 2;
	uint8_t written : 1;
	uint8_t escaped : 1;
	uint8_t stack_slice : 1;
	uint8_t by_ref : 1;
	uint8_t view : 1;
	uint8_t placement : 1;
	uint8_t is_template : 1;
	uint8_t is_instance : 1;
} Symbol;

#define SYM_FLAG_ASSIGNED 1
#define SYM_FLAG_NULL_KNOWN 2
#define SYM_FLAG_STACK 4

typedef struct SymbolTable {
	uint32_t *buckets;
	uint32_t bucket_count;

	Symbol *symbols;
	uint32_t count;
	uint32_t cap;

	uint32_t *active;
	uint32_t act_count;
	uint32_t act_cap;

	uint32_t *flag_syms;
	uint32_t *flag_pos;
	uint32_t flag_count;
	uint32_t flag_cap;
} SymbolTable;

void symtab_init (SymbolTable *t, Arena *arena);
uint32_t symtab_declare (SymbolTable *t, Arena *arena, const Symbol *sym);
void symtab_rename (SymbolTable *t, uint32_t sym, char *name, uint16_t len);
uint32_t symtab_find (SymbolTable *t, char *name, uint16_t len);
uint32_t symtab_find_hidden (SymbolTable *t, char *name, uint16_t len, uint32_t floor);
uint32_t symtab_find_at (SymbolTable *t, char *name, uint16_t len, uint32_t depth, uint32_t after);
void symtab_pop_scope (SymbolTable *t, uint32_t mark);
void symtab_save_flags (SymbolTable *t, uint8_t *dst, uint32_t mark);
void symtab_load_flags (SymbolTable *t, uint8_t *src, uint32_t mark);
void symtab_intersect_flags (SymbolTable *t, uint8_t *dst, uint32_t mark);
void symtab_clear_pending (SymbolTable *t);

#endif
