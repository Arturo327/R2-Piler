var trace : i64 = 0;

class B {
	x : i64;
	init (self, x : i64 = 9) {
		self.x = x;
		trace = trace * 10 + self.x;
	}
}

class D(B) {
	y : i64;
	init (self, x : i64) {
		self.y = 7;
		super(x);
	}
}

class R {
	x : i64;
	init (self, x : i64) {
		self.x = x;
		trace = trace * 10 + self.x;
	}
}

class E(R) {
	y : i64;
	init (self, x : i64, c : i64) {
		self.y = 7;
		if (c != 0) { super(x); } else { super(x + 1); }
	}
}

pub fn main () : i64 {
	var d : D = D(5);
	if (d.x != 5 || d.y != 7) return 1;
	if (trace != 5) return 2;
	trace = 0;
	var e : E = E(3, 0);
	if (e.x != 4 || e.y != 7) return 3;
	if (trace != 4) return 4;
	trace = 0;
	var e2 : E = E(3, 1);
	if (e2.x != 3) return 5;
	if (trace != 3) return 6;
	return 0;
}
