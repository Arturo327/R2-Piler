class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
}

class D(B) {
	y : i64;
	init (self, x : i64, c : i64) {
		if (c != 0) { super(x); }
		self.y = 7;
		self.x = self.x;
	}
}

pub fn main () : i64 {
	return sizeof(D) as i64 * 0;
}
