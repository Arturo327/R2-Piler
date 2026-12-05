#ifndef CIMPORT_PLUGIN_H
#define CIMPORT_PLUGIN_H

struct Compiler;
struct CompilerOpts;

#define CIMP_PLUGIN_RUN "cimp_plugin_run"
#define CIMP_PLUGIN_POST_SEMA "cimp_plugin_post_sema"

typedef int (*CImpRunFn)(struct Compiler *c, const struct CompilerOpts *opts);
typedef void (*CImpPostFn)(struct Compiler *c);

int cimp_plugin_run (struct Compiler *c, const struct CompilerOpts *opts);
void cimp_plugin_post_sema (struct Compiler *c);

#endif
