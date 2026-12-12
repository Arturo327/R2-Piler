var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

pub fn main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	defer (n) add(n);
	if (m == 2) { m = 3; }
	sink(m);
	var s : i64 = seen;
	return s - 1;
}
