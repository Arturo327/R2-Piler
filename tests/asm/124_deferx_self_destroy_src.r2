var ev : i64 = 0;

class A {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + 1; }
}

class B(A) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; ev = ev * 10 + 2; }
}

class D(B) {
	z : i64;
	init (self, x : i64, y : i64, z : i64) { super(x, y); self.z = z; }
	destroy (self) {
		defer (self) ev = ev * 10 + 9;
		self.z = self.z;
		ev = ev * 10 + 3;
	}
}

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) {
		defer (self) ev = ev * 10 + 9;
		self.x = self.x;
		ev = ev * 10 + 5;
	}
}

pub fn main () : i64 {
	var d : D = D(1, 2, 3);
	drop d;
	if (ev != 3219) return 1;
	ev = 0;
	var c : C = C(5);
	drop c;
	if (ev != 59) return 2;
	return 0;
}
