var hits : i64 = 0;

class C {
	x : i64;
	y : i64;
	init (self, x : i64, y : i64) { self.x = x; self.y = y; }
	destroy (self) { self.x = self.x; self.y = self.y; hits = hits * 10 + 1; }
}

fn make () : C { return C(3, 4); }

pub fn main () : i64 {
	var c : C = make();
	var r : i64 = c.x + c.y;
	if (r != 7) return 1;
	if (hits != 1) return 2;
	return 0;
}
