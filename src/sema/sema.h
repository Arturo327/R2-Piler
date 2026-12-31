#ifndef SEMA_H
#define SEMA_H

#include <stdint.h>

#include "arena/arena.h"
#include "error/error.h"
#include "imports/imports.h"
#include "parser/ast.h"
#include "sema/symbol.h"

typedef struct DeadWrite {
	uint32_t sym;
	uint32_t node;
} DeadWrite;

typedef struct AggPlace {
	uint32_t sym;
	uint32_t place;
	uint32_t node;
	uint32_t slot;
} AggPlace;

typedef struct ImportLink {
	uint32_t node;
	const char *sym;
} ImportLink;

typedef struct GlobalRelease {
	uint32_t node;
	const char *sym;
} GlobalRelease;

typedef struct ImportFx {
	char *sym;
	uint16_t sym_len;
	uint16_t effect_count;
	uint8_t *effects;
	uint16_t ret_count;
	uint8_t *ret_present;
	char **ret_destroy;
	uint16_t *ret_destroy_len;
	uint8_t has_fx;
	uint8_t has_vararg;
	uint8_t vararg_effect;
	uint8_t has_ret_alias;
	uint16_t ret_alias;
	uint8_t has_ret_effect;
	uint8_t ret_effect;
	char *ret_release;
	uint16_t ret_release_len;
	uint16_t param_rel_count;
	char **param_releases;
	uint16_t *param_release_len;
	uint8_t *param_own_fn;
} ImportFx;

typedef struct PreArg {
	uint32_t node;
	TypeId type;
} PreArg;

typedef struct TmplInfo {
	uint32_t decl;
	uint32_t module;
	const char *origin_mod;
	const char *hash;
	const char *origin_file;
	char *origin_src;
	uint8_t is_method;
	uint8_t registered;
} TmplInfo;

typedef struct TmplInstance {
	const char *origin_mod;
	const char *hash;
	const char *arg_key;
	const char *link;
	uint32_t decl;
	uint32_t sym;
	uint8_t generated;
	uint8_t imported;
	uint8_t checking;
	uint8_t is_public;
} TmplInstance;

typedef struct TmplFrame {
	char *name;
	const char *file;
	char *src;
	ErrorLoc loc;
} TmplFrame;

typedef struct WarnSeen {
	char *file;
	int line;
	int col;
	int len;
	char *msg;
} WarnSeen;

struct CImport;

typedef struct Sema {
	SymbolTable table;

	AST *ast;
	ErrorReporter *err;
	Arena *arena;

	uint32_t *init_order;
	uint32_t init_order_count;
	uint32_t init_order_cap;

	uint32_t *statics;
	uint32_t static_count;
	uint32_t static_cap;

	DeadWrite *dead;
	uint32_t dead_count;
	uint32_t dead_cap;

	AggPlace *places;
	uint32_t place_count;
	uint32_t place_cap;

	AggPlace *dead_places;
	uint32_t dead_place_count;
	uint32_t dead_place_cap;

	uint32_t write_root;
	uint32_t addr_operand;
	uint32_t curr_fn;
	TypeId curr_class;

	uint32_t depth;
	uint32_t loop_depth;
	uint32_t defer_loop_base;
	int in_defer;
	uint32_t init_node;
	uint32_t expr_depth;
	TypeId curr_ret;
	uint32_t curr_ret_list;
	uint8_t too_deep;
	uint8_t ref_arg;
	uint8_t in_imported;
	uint8_t type_retry;
	uint32_t type_deferred;

	const char *mod_name;
	uint16_t mod_len;
	uint8_t mod_seen;

	const char **deps;
	uint16_t *dep_lens;
	uint32_t dep_count;
	uint32_t dep_cap;

	ImportModule *modules;
	GlobalRelease *global_releases;
	uint32_t global_release_count;
	uint32_t global_release_cap;
	TypeFx *type_fx;
	uint32_t type_fx_count;
	uint32_t type_fx_cap;
	uint32_t alloc_sym;
	uint32_t dealloc_sym;
	const char *alloc_link;
	const char *dealloc_link;
	uint32_t alloc_module;
	uint8_t has_alloc_pair;
	uint32_t module_count;
	uint32_t module_cap;
	uint32_t *module_order;
	uint32_t module_order_count;
	uint32_t module_order_cap;
	NameIndex module_index;
	ImportAlias *aliases;
	uint32_t alias_count;
	uint32_t alias_cap;
	NameIndex alias_index;
	ImportBinding *bindings;
	uint32_t binding_count;
	uint32_t binding_cap;
	NameIndex binding_index;
	AliasReexport *alias_reexports;
	uint32_t alias_reexport_count;
	uint32_t alias_reexport_cap;

	char **c_headers;
	uint16_t c_header_count;
	struct CImport *cimport;

	ImportLink *links;
	uint32_t link_count;
	uint32_t link_cap;
	uint32_t *link_map;
	uint32_t link_map_size;

	uint8_t *flag_stack;
	uint32_t flag_cap;
	uint32_t flag_top;

	PreArg *pre_args;
	uint32_t pre_count;
	uint32_t pre_cap;
	TypeId fn_expected;

	ImportFx *import_fx;
	uint32_t import_fx_count;
	uint32_t import_fx_cap;

	TmplInfo *tmpl_infos;
	uint32_t tmpl_info_count;
	uint32_t tmpl_info_cap;
	TmplInstance *instances;
	uint32_t instance_count;
	uint32_t instance_cap;
	uint32_t tmpl_origin_mod;
	const char *mod_mangle;
	uint32_t sym_floor;
	uint8_t hide_locals;
	TmplFrame *tmpl_frames;
	uint32_t tmpl_frame_count;
	uint32_t tmpl_frame_cap;
	WarnSeen *warn_seen;
	uint32_t warn_seen_count;
	uint32_t warn_seen_cap;
} Sema;

void sema_init (Sema *sema, Arena *arena, AST *ast, ErrorReporter *err);
void sema_add_import_link (Sema *s, uint32_t node, const char *sym);
const char *sema_import_link (Sema *s, uint32_t node);
ImportFx *sema_find_import_fx (Sema *s, const char *sym, uint16_t len);
void sema_run (Sema *sema);
void dump_symbols (Sema *s);

#endif

uint8_t *sema_flags_push (Sema *s, uint32_t n);
void sema_flags_pop (Sema *s, uint32_t n);
