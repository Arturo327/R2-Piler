#ifndef API_H
#define API_H

typedef int (*BinOp) (int, int);

int apply (int (*cb) (int), int v);
int apply2 (int (*cb) (int, int), int a, int b);
int sum (int n, ...);

#endif