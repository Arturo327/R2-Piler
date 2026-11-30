#ifndef DWARF_H
#define DWARF_H

#include "codegen/codegen.h"

typedef struct DwFnData {
	uint32_t fn;
	uint32_t block_count;
	uint32_t frame;
	int8_t *homes;
	uint32_t *slots;
	uint8_t *labeled;
	uint8_t *cstate;
	int64_t *cvals;
	uint32_t *block_of;
} DwFnData;

void dwarf_init (CodeGen *c);
void dwarf_release (CodeGen *c);
void dwarf_make_file (CodeGen *c, const char *path);
void dwarf_make_loc (CodeGen *c, uint16_t line);
void dwarf_capture (CodeGen *c, const DwFnData *d);
void dwarf_make_sections (CodeGen *c);

#endif
