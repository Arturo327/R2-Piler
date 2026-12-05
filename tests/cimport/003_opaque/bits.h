#ifndef BITS_H
#define BITS_H

struct Flags { unsigned a : 3; unsigned b : 5; };

struct Flags *make_flags (unsigned v);
unsigned read_flags (struct Flags *f);

#endif