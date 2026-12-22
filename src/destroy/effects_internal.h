#ifndef DESTROY_EFFECTS_INTERNAL_H
#define DESTROY_EFFECTS_INTERNAL_H

#include "destroy/destroy.h"
#include "parser/ast.h"

typedef struct RetCellSpec {
	Destroyer *d;
	IRFn *fn;
	ASTNode *rn;
	TypeFx *fx;
	uint32_t slot;
	int n;
	uint8_t *eff;
	const char **rel;
} RetCellSpec;

typedef struct SynCopySpec {
	Destroyer *d;
	IRDefer *df;
	uint32_t src_regs;
	TypeId *src_types;
	uint8_t *src_addr;
	int32_t *map;
	uint32_t param;
} SynCopySpec;

const char *default_release (IR *ir);
const char *resolve_iface_sym (Destroyer *d, const char *s, uint16_t len, uint16_t line);
const char *resolve_source_name (Destroyer *d, const char *name, uint16_t len, uint16_t line, uint16_t col);
TypeId fn_first_param (Destroyer *d, IRFn *fn, int *known);
int fn_param_ptr_like (Destroyer *d, IRFn *fn);
uint16_t fn_line (Destroyer *d, IRFn *fn);
TypeFx *fx_at (Destroyer *d, uint32_t node, uint16_t level);
int has_fx (Destroyer *d, uint32_t node);
uint32_t fx_lo (Destroyer *d, uint32_t node);
void ensure_param_annot (IR *ir, IRFn *fn);
void ensure_param_releases (IR *ir, IRFn *fn);
void ensure_param_cells (IR *ir, IRFn *fn);
void ensure_ret_annot (IR *ir, IRFn *fn, uint32_t n);
void ensure_ret_cells (IR *ir, IRFn *fn, uint32_t n);
int type_ptr_like (TypeId t);
void apply_decl_effects (Destroyer *d, IRFn *fn);
void apply_import_fx (Destroyer *d, IRFn *fn);
void apply_family_effects (Destroyer *d);
int create_syn_defers (Destroyer *d);

#endif
