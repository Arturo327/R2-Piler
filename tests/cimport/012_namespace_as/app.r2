import C "calc.h" as c;

pub fn main () : i64
{
	if (c::add(2, 3) != 5) { return 1; }
	if (c::counter != 40) { return 2; }
	if (c::greet()[0] != 'o') { return 3; }
	return 0;
}
