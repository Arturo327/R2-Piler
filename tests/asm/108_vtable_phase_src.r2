var seen : i64 = 0;

class B {
	x : i64;
	init (self, x : i64) {
		self.x = x;
		seen = seen * 100 + self.f();
	}
	virtual fn f (self) : i64 { return self.x; }
	destroy (self) { seen = seen * 100 + self.f(); }
}

class D(B) {
	y : i64;
	init (self, x : i64, y : i64) {
		super(x);
		self.y = y;
	}
	fn f (self) : i64 { return self.y + 90; }
	destroy (self) { self.y = self.y; seen = seen * 100 + self.y; }
}

class H(B) {
	y : i64;
	fn f (self) : i64 { return self.x * 7 + self.y; }
}

pub fn main () : i64 {
	var d : D = D(3, 4);
	var p : ptr B = $d;
	if (p.f() != 94) return 1;
	if (seen != 3) return 2;
	drop d;
	if (seen != 30403) return 3;
	seen = 0;
	var h : H = H(5);
	h.y = 1;
	var hp : ptr B = $h;
	if (hp.f() != 36) return 4;
	if (seen != 5) return 5;
	drop h;
	if (seen != 505) return 6;
	return 0;
}
