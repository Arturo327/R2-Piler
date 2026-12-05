import C "calc.h";

pub fn main () : i64
{
	if (calc::add(2, 3) != 5) { return 1; }
	if (calc::counter != 40) { return 2; }
	if (calc::greet()[0] != 'o') { return 3; }
	return 0;
}