class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
}

class D(B) {
	y : i64;
	init (self, x : i64) {
		super(x);
		super(x + 1);
		self.y = x;
	}
}
