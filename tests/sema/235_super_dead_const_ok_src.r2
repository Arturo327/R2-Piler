class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
}

class D(B) {
	y : i64;
	init (self, x : i64) {
		if (0) { } else { super(x); }
		if (0) { super(x); super(x); } elif (0) { super(x + 1); super(x + 1); } else { self.y = x; }
	}
}
