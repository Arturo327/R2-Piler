import C "anon.h";

pub fn main () : i64
{
	var t : anon::Tagged = {};

	t.i = 7;
	if (t.i != 7) { return 1; }
	t.lo = 3;
	if (t.lo != 3) { return 2; }
	if (sizeof(anon::Tagged) + anon::base() != 12) { return 3; }
	if (offsetof(anon::Tagged, i) + anon::base() != 4) { return 4; }
	if (offsetof(anon::Tagged, lo) + anon::base() != 8) { return 5; }
	return 0;
}