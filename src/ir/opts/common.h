#ifndef IR_COMMON_H
#define IR_COMMON_H

#include "ir/opt.h"

void kill_instr (IRInstr *in);
void kill_branch (IR *ir, OptFn *f, IRInstr *in);
IRInstr *next_real (IRInstr *code, uint32_t from, uint32_t count);
int try_move (OptFn *f, IRInstr *in, uint32_t src);
void track_const (OptFn *f, IRInstr *in);

int reg_const (Optimizer *opt, OptFn *f, uint32_t reg, int64_t *val);
void to_const (OptFn *f, IRInstr *in, int64_t v);
int simplify_instr (Optimizer *opt, OptFn *f, IRInstr *in);
uint32_t visible_globals (IR *ir, Arena *a, uint32_t *out);

int opt_propagate (Optimizer *opt, OptFn *f);
int opt_fold (Optimizer *opt, OptFn *f);
int opt_cse (Optimizer *opt, OptFn *f);
int opt_coalesce (Optimizer *opt, OptFn *f);
int opt_dce (Optimizer *opt, OptFn *f);
int opt_live_dce (Optimizer *opt, OptFn *f);
int opt_unreachable (Optimizer *opt, OptFn *f);
int opt_jumps (Optimizer *opt, OptFn *f);
int opt_strength (Optimizer *opt, OptFn *f);
int opt_globals (Optimizer *opt, OptFn *f);
int opt_dse (Optimizer *opt, OptFn *f);
int opt_loops (Optimizer *opt, OptFn *f);
int opt_disp (Optimizer *opt, OptFn *f);
int opt_frame (Optimizer *opt, OptFn *f);
int opt_fields (Optimizer *opt, OptFn *f);
void sroa_ir (IR *ir, Arena *a);
int inline_ir (IR *ir, Arena *arena);
int fold_pure_calls (IR *ir, Arena *a);

void analyze_fn (Optimizer *opt, OptFn *f);
void analyze_widths (Optimizer *opt, OptFn *f);
void optimize_fn (Optimizer *opt, OptFn *f);
void run_static_init (Optimizer *opt);

#endif
