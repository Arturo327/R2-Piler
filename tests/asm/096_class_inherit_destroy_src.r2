var order : i64 = 0;

class A {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; order = order * 10 + 1; }
}

class B(A) {
	y : i64;
	init (self, y : i64) { super(2); self.y = y; }
	destroy (self) { self.y = self.y; order = order * 10 + 2; }
}

class C(B) {
	z : i64;
	init (self, z : i64) { super(3); self.z = z; }
}

pub fn main () : i64 {
	var c : C = C(4);
	drop c;
	var a : A = A(1);
	reset a(5);
	drop a;
	return order;
}
