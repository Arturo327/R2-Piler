import "core";

pub var hits : i64 = 0;

pub class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

pub class D(B) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; hits = hits * 10 + 2; }
}

pub fn make () : ptr B { return new D(3, 4); }
pub fn make2 () : ptr B { return make(); }
pub fn zero () { hits = 0; }
