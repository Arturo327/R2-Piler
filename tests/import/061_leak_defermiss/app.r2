var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }

pub fn main () : i64 {
	var n : i64 = 1;
	defer (n) add(n);
	if (n == 2) { n = 3; }
	var s : i64 = seen;
	return s - 1;
}
