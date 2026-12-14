var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
pub fn main () : i64 {
	var j : i64 = 0;
	while (j < 3) {
		j = j + 1;
		var k : i64 = 0;
		while (k < 10) {
			k = k + 1;
			if (k == 1) { continue 2; }
			if (k == 2) { break 2; }
			add(k);
		}
	}
	return seen;
}
