#include "include/hovl.h"

int main (void)
{
	C c;

	_r2_o_4hovl_1C_init(&c);
	if (_r2_m_4hovl_1C_3get_1pCC(&c) != 0) return 1;
	if (_r2_m_4hovl_1C_3get_2pCCi64(&c, 5) != 5) return 2;
	return 0;
}