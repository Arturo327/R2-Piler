var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }

pub fn main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	defer (n) add(n);
	if (m == 2) { m = 3; }
	var s : i64 = seen;
	return s - 1;
}
