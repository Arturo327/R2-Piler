var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
pub fn main () : i64 {
	var i : i64 = 0;
	while (i < 3) {
		i++;
		var n : i64 = i * 10;
		defer (n) add(n);
		if (i == 1) continue;
		if (i == 3) break;
	}
	return seen - 1230;
}
