#ifndef X86_64_H
#define X86_64_H

#include "codegen/codegen.h"

int gen_x86_64 (CodeGen *c);
int x86_dwarf_reg (unsigned home);
int32_t x86_dwarf_slot (uint32_t slot);

#endif
