#include "include/hvo.h"

int main (void)
{
	V a, b, c, d;

	_r2_o_3hvo_1V_init_1pCV(&a);
	_r2_o_3hvo_1V_init_2pCVi64(&b, 4);
	c = _r2_o_3hvo_1V_add_2pCVCV(&a, b);
	d = _r2_o_3hvo_1V_add_2pCVi64(&a, 10);
	return (int)(c.v + d.v);
}
