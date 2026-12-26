class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
}

class D(B) {
	y : i64;
	init (self, x : i64, c : i64) {
		if (c != 0) { return; }
		super(x);
		self.y = x;
	}
}
