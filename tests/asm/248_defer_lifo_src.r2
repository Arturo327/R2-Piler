var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var n : i64 = 1;
	defer (n) add(1);
	defer (n) add(2);
	var u : i64 = n;
	sink(u);
	var s : i64 = seen;
	return s - 21;
}
