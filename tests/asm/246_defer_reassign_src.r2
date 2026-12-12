var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
pub fn main () : i64 {
	var n : i64 = 1;
	defer (n) add(n);
	if (seen != 0) return 90;
	n = 2;
	var s : i64 = seen;
	return s * 10 + n - 12;
}
