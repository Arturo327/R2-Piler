#ifndef A_H
#define A_H

typedef struct Scale { int v; } Scale;
typedef struct H *Handle;
typedef enum { MODE_A = 2 } Mode;

int c1fn (Mode m, Scale *s, Handle h);

#endif
