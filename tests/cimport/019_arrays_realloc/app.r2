import C "big.h";

pub fn main () : i64
{
	var s : big::S160 = {};

	s.pad = 1;
	s.tail = 2;
	return s.pad + s.tail - 3;
}
