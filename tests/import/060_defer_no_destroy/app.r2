var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var n : i64 = 1;
	defer (n) add(n);
	n = 2;
	sink(n);
	return seen;
}
