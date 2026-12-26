var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
}

fn bump () : i64 {
	static var s : C = C(1);
	s = C(s.x + 1);
	return s.x;
}

pub fn main () : i64 {
	if (bump() != 2 || ev != 1) return 1;
	if (bump() != 3 || ev != 12) return 2;
	if (bump() != 4 || ev != 123) return 3;
	return 0;
}
