import "core";

pub var hits : i64 = 0;

pub fn zero () { hits = 0; }

pub class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	virtual fn get (self) : i64 { return self.x; }
	virtual fn die (self) { var _p : ptr B = self; delete _p; }
	virtual fn wipe (self) { var _p : ptr B = self; drop _p; }
	fn touch (self) : i64 { return self.x + 1; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

pub class D(B) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	fn get (self) : i64 { return self.y; }
	destroy (self) { self.y = self.y; hits = hits * 10 + 2; }
}

pub class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	fn touch (self) : i64 { return self.x + 1; }
	fn die (self) { var _p : ptr C = self; delete _p; }
	fn wipe (self) { var _p : ptr C = self; drop _p; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 5; }
}

pub fn make () : ptr B { return new D(3, 4); }
