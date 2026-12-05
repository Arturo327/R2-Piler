import C "calc.h";

pub fn main () : i64
{
	if (add(2, 3) != 5) { return 1; }
	if (counter != 40) { return 2; }
	if (greet()[0] != 'o') { return 3; }
	return 0;
}