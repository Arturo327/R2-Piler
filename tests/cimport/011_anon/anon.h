#ifndef ANON_H
#define ANON_H

struct Tagged {
	int tag;
	union { int i; unsigned char b[4]; };
	struct { short lo; short hi; };
};

int base (void);

#endif