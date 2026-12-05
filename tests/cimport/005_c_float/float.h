#ifndef FLOAT_H
#define FLOAT_H

typedef long double big;

typedef struct Pair {
	float x;
	double y;
} Pair;

double scale (double x);
float pair_sum (const Pair *p);
int ok (int x);
int check_f64 (const char *tag, ...);

#endif
