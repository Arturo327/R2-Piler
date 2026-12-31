import "mid";

pub fn main () : i64 {
	var m : c1::Mode = c1::Mode.MODE_A;
	var s : c2::Scale = { .v = 9 };
	var h : c1::Handle = NULL;
	return mid::both(m, $s, h) == 2 ? 0 : 1;
}
