#include "include/inh.h"

int main(void) {
	Der d;
	_r2_o_3inh_3Der_init(&d, 3, 4);
	if (d.a != 3 || d.b != 4) return 1;
	if (_r2_m_3inh_3Der_3sum_1pCDer(&d) != 7) return 2;
	if (_r2_m_3inh_3Der_3get_1pCDer(&d) != 7) return 3;
	if (_r2_m_3inh_4Base_5twice_1pCBase((Base *)&d) != 6) return 4;
	return 0;
}
