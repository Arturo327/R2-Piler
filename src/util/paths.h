#ifndef PATHS_H
#define PATHS_H

#include "arena/arena.h"

char *relative_source_path (Arena *a, const char *source, const char *canon);
int valid_module_name (const char *name, size_t len);

#endif