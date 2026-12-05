class A {
	v : i64;
	init (self) { self.v = 0; }
	init (self) { self.v = 1; }
	init (self, x : i32) { self.v = x as i64; }
	init (self, x : u32) { self.v = x as i64; }
	op - (self, k : i64) : A { return A(); }
	op - (self, k : i64) : A { return A(); }
	op + (self, k : i32) : A { return A(); }
	op + (self, k : u32) : A { return A(); }
	op = (self, k : i64) : void { }
}

class B {
	x : i64;
	init (self) { self.x = 0; }
	op == (self, k : i64) : i64 { return k; }
	op == (self, k : i32) : i64 { return k as i64; }
}

class C {
	n : i64;
	init (self) { self.n = 0; }
	op [] (self, i : i32) : ptr i64 { return $self.n; }
	op [] (self, i : u32) : ptr i64 { return $self.n; }
}

class D {
	n : i64;
	init (self) { self.n = 0; }
	op * (self, k : i32) : D { return D(); }
	op * (self, k : u32) : D { return D(); }
}

class E {
	n : i64;
	init (self) { self.n = 0; }
	op += (self, k : i32) : void { self.n = self.n + k as i64; }
	op += (self, k : u32) : void { self.n = self.n + k as i64; }
	op + (self, k : i64) : E { return E(); }
}

pub fn main () : i64 {
	var a : A = A(1);
	var b : A = a + 1;
	var c : A = a + "x";
	var d : D = D();
	var e : D = d * 1;
	var x : B = B();
	var y : B = B();
	var q : i64 = x == y;
	var f : E = E();
	var g : E = E();
	f += 1;
	g += "x";
	var m : C = C();
	var _z : i64 = m[1];
	return 0;
}
