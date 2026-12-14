var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
pub fn main () : i64 {
	var d : i64 = 3;
	{
		defer {
			switch (d) {
				case (0) { add(0); }
				case (1) { add(1); }
				case (2) { add(2); }
				case (3) { add(3); }
				case (4) { add(4); }
				case (5) { add(5); }
				case (6) { add(6); }
				case (7) { add(7); }
				default { add(8); }
			}
		}
		add(9);
	}
	return seen;
}
