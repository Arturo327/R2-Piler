#include "include/chain.h"

int main (void)
{
	C c;

	_r2_o_5chain_1C_init(&c, 4);
	if (_r2_m_5chain_1C_3set_2pCCi64(&c, 9) != &c) return 1;
	if (_r2_m_5chain_1C_3get_1pCC(&c) != 9) return 2;
	return 0;
}
