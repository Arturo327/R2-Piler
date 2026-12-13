fn sink (q : ptr i64) : void { }

pub fn main (argc : i64) : i64 {
	arr a : (ptr i64)[2] = {NULL, NULL};
	var k : i64 = argc;

	defer (a[k]) sink (a[k]);
	return 0;
}
