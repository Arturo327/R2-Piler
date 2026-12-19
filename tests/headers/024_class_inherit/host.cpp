#include "include/inh.h"

int main() {
	Der d(3, 4);
	if (d.sum() != 7) return 1;
	if (d.get() != 7) return 2;
	if (d.twice() != 6) return 3;
	if (d.a != 3 || d.b != 4) return 4;
	return 0;
}
