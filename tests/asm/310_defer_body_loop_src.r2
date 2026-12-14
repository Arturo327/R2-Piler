var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
pub fn main () : i64 {
	{
		defer {
			var k : i64 = 0;
			while (k < 10) {
				k = k + 1;
				if (k == 3) { continue; }
				if (k == 6) { break; }
				add(k);
			}
		}
		add(1);
	}
	return seen - 11245;
}
