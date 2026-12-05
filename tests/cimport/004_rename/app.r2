import C "coll.h";

pub fn main () : i64
{
	var v : foo_t = {.x = 4};

	if (foo() != 3) { return 1; }
	if (v.x != 4) { return 2; }
	return 0;
}