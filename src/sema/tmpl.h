#ifndef SEMA_TMPL_H
#define SEMA_TMPL_H

#include "sema/sema.h"

typedef struct TmplBind {
	const char *name;
	uint16_t len;
	TypeId type;
} TmplBind;

typedef struct TmplWhy {
	int kind;
	int arg;
	int missing;
	uint32_t min_args;
	uint32_t max_args;
	uint32_t got_args;
	const char *name;
	uint16_t name_len;
	TypeId got;
	const char *want_text;
} TmplWhy;

enum {
	TMPL_WHY_NONE = 0,
	TMPL_WHY_ARITY,
	TMPL_WHY_NAMED,
	TMPL_WHY_DUPLICATE,
	TMPL_WHY_SPREAD,
	TMPL_WHY_ARG_TYPE,
	TMPL_WHY_INFER,
	TMPL_WHY_EXPLICIT
};

typedef struct TmplArg {
	uint32_t arg;
	uint32_t expr;
	const char *name;
	uint16_t name_len;
	TypeId type;
	int named;
	int spread;
	int deferred;
} TmplArg;

typedef struct TmplShape {
	TmplArg *args;
	uint32_t count;
} TmplShape;

static inline int is_tmpl_decl (Sema *s, uint32_t decl)
{
	return s->ast->nodes[decl].tmpl != NO_TMPL;
}

void init_tmpl_state (Sema *s);
uint32_t tmpl_param_count (Sema *s, uint32_t decl);
TmplInfo *tmpl_find_info (Sema *s, uint32_t decl);
TmplInfo *tmpl_info_by_id (Sema *s, const char *mod, const char *hash);
const char *tmpl_current_mod (Sema *s);
const char *tmpl_decl_hash (Sema *s, uint32_t decl);
void tmpl_register_info (Sema *s, uint32_t decl, uint32_t module, const char *origin_mod, const char *hash, uint8_t is_method);
void tmpl_attach_origin (Sema *s, uint32_t decl, const char *file, char *src);
char *tmpl_sig_key (Sema *s, uint32_t decl);
int tmpl_decls_equal (Sema *s, uint32_t a, uint32_t b);
const char *tmpl_local_hash (Sema *s, uint32_t decl);
void tmpl_register_local (Sema *s, uint32_t decl, uint8_t is_method);
int tmpl_resolve_explicit_args (Sema *s, uint32_t call_idx, TypeId *out, uint16_t *out_count, uint32_t *use);
int tmpl_infer_args (Sema *s, uint32_t decl, const TmplShape *sh, int skip_self, const TypeId *explicit_args, uint16_t explicit_count, TypeId *out, uint16_t *out_count, int *missing, TmplWhy *why);
int tmpl_check_constraints (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs, uint32_t use, int report);
char *tmpl_constraint_fail_reason (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs);
char *tmpl_decl_label (Sema *s, uint32_t decl);
const char *tmpl_type_text (Sema *s, uint32_t owner, uint16_t tn, TypeId dt);
int tmpl_diag_allow (void *ctx, ErrorLevel level, const char *file, ErrorLoc loc, const char *msg);
void tmpl_diag_after (void *ctx, ErrorLevel level);
uint32_t tmpl_instantiate (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs, uint32_t use);
uint32_t tmpl_preview (Sema *s, uint32_t decl, const TypeId *args, uint16_t nargs, int *ephemeral);
uint32_t tmpl_max_subtree (Sema *s);
void tmpl_mark_refs (Sema *s);
int tmpl_type_args_valid (Sema *s, TypeId type, uint32_t use);
TmplInstance *tmpl_find_instance (Sema *s, const char *mod, const char *hash, const char *arg_key);
const char *tmpl_type_key_string (Sema *s, const TypeId *args, uint16_t nargs);
int tmpl_validate_decl (Sema *s, uint32_t decl, int is_method, TypeId owner);
int tmpl_decl_public (Sema *s, uint32_t decl);
uint32_t tmpl_declare_named (Sema *s, uint32_t decl, const char *name, uint16_t len, TypeId owner, int is_method);
void tmpl_declare_top (Sema *s, uint32_t decl);
void tmpl_register_import_instance (Sema *s, const char *mod, const char *hash, const char *arg_key, const char *link);
void sema_type_fx_add (Sema *s, const TypeFx *fx);

static inline void tmpl_declare_method (Sema *s, uint32_t decl, TypeId owner, const char *qname, uint16_t qlen)
{
	if (!tmpl_validate_decl(s, decl, 1, owner)) return;
	tmpl_declare_named(s, decl, qname, qlen, owner, 1);
}

#endif
