import C "anon.h";

pub fn main () : i64
{
	var t : Tagged = {};

	t.i = 7;
	if (t.i != 7) { return 1; }
	t.lo = 3;
	if (t.lo != 3) { return 2; }
	if (sizeof(Tagged) + base() != 12) { return 3; }
	if (offsetof(Tagged, i) + base() != 4) { return 4; }
	if (offsetof(Tagged, lo) + base() != 8) { return 5; }
	return 0;
}