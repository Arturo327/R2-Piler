var hits : i64 = 0;

class V {
	a : i64;
	init (self, a : i64) { self.a = a; }
	virtual fn f (self) : i64 { return self.a + 1; }
	virtual fn g (self) : i64 { return self.a + 2; }
	destroy (self) { self.a = self.a; hits = hits * 10 + 1; }
}

class W(V) {
	fn f (self) : i64 { return self.a * 10; }
	destroy (self) { self.a = self.a; hits = hits * 10 + 4; }
}

class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 2; }
}

class D(B) {
	virtual fn h (self) : i64 { return self.x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 3; }
}

fn case_a () : i64 {
	var v : V = V(5);
	var r : i64 = v.f() + v.g();
	return r;
}

fn case_b () : i64 {
	var d : D = D(4);
	defer (d) hits = hits + 10;
	var r : i64 = d.h();
	return r;
}

fn case_c () : i64 {
	var w : W = W(3);
	var p : ptr V = $w;
	var r : i64 = p.f();
	return r;
}

pub fn main () : i64 {
	var a : i64 = case_a();
	if (a != 13 || hits != 1) return 21;
	var b : i64 = case_b();
	if (b != 4 || hits != 1132) return 22;
	var c : i64 = case_c();
	if (c != 30 || hits != 113241) return 23;
	return 0;
}
