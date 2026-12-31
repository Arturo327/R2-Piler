#ifndef SHARED_H
#define SHARED_H

struct Thing {
#ifdef BIG
	long x;
#else
	int x;
#endif
};

#endif
