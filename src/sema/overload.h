#ifndef SEMA_OVERLOAD_H
#define SEMA_OVERLOAD_H

#include <stdint.h>

#include "parser/ast.h"
#include "sema/sema.h"

int fn_overloadable (Sema *s, uint32_t decl);
int fn_signatures_equal (Sema *s, uint32_t a, uint32_t b);
int sema_resolve_call (Sema *s, uint32_t idx);
int sema_fn_value_expected (Sema *s, uint32_t idx, TypeId want);
int sema_resolve_tmpl_value (Sema *s, uint32_t idx, TypeId want);
int sema_fn_name_overloaded (Sema *s, uint32_t idx);
int sema_pre_arg_type (Sema *s, uint32_t node, TypeId *out);
int sema_pre_arg_add (Sema *s, uint32_t node, TypeId type);
void sema_pre_args_clear (Sema *s);

typedef struct MethodRef {
	TypeId cls;
	const char *name;
	uint16_t len;
	int dot_form;
} MethodRef;

int sema_resolve_method (Sema *s, uint32_t idx, const MethodRef *ref, uint32_t *chosen);
int sema_resolve_op (Sema *s, TypeId cls, uint8_t op, const uint32_t *args,
		uint32_t count, int checked, uint32_t *chosen, uint32_t use);
int sema_resolve_init (Sema *s, uint32_t idx, TypeId cls, uint32_t *chosen);
void sema_report_op_overload (Sema *s, uint32_t idx, uint8_t op, int kind);
void sema_report_init_overload (Sema *s, uint32_t idx, TypeId cls, int kind);

#endif
