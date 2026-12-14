var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { sink(self.x); }
}
pub fn main () : i64 {
	var c : C = C(1);
	defer (c) {
		switch (c.x) {
			case (0) { add(20); }
			case (1) { add(21); }
			case (2) { add(22); }
			case (3) { add(23); }
			case (4) { add(24); }
			case (5) { add(25); }
			default { add(29); }
		}
	}
	c = C(2);
	sink(c.x);
	return seen - 21;
}
