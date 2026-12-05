import C "coll.h";

pub fn main () : i64
{
	var v : coll::foo_t = {.x = 4};

	if (coll::foo() != 3) { return 1; }
	if (v.x != 4) { return 2; }
	return 0;
}