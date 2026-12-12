var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

pub fn main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	if (n == 1) { sink(n); }
	defer (n) add(n);
	m = 2;
	var s : i64 = seen;
	sink(m);
	return s - 1;
}
