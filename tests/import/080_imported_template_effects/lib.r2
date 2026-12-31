import "core";

pub var hits : i64 = 0;

pub class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { hits += self.x; }
}

pub fn make<T: class, init> () : ptr T { return new T(5); }

pub fn seed () : i64 {
	var p : ptr C = make<C>();
	return p.x;
}
