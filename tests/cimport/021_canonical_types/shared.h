#ifndef SHARED_H
#define SHARED_H

typedef enum { VAL_A = 3 } E;
typedef struct Point { int x; int y; } Point;
typedef struct CUstream_st *Stream;

int fa (E e, Point *p, Stream st);
int fv (void *p);

#endif
