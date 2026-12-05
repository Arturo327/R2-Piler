#ifndef LAYOUT_H
#define LAYOUT_H

typedef struct Point { int x; int y; } Point;
typedef union Value { long i; unsigned char b[8]; } Value;
typedef enum Color { RED = 1, GREEN = 2, BLUE = -3 } Color;
struct Mixed { unsigned char a; int b; short c; };
struct Pair { struct Point a; struct Point b; };
struct HasDouble { double d; int i; };
typedef int (*BinOp) (int, int);

int base (void);

#endif