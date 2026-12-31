import "core";

pub var hits : i64 = 0;

pub class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { hits += self.x; }
}

pub fn rel (p : ptr C) : void {
	if (p == NULL) { }
	hits += 1;
}

pub fn tf<T> (p : own(rel) ptr T) : i64 {
	if (p == NULL) { }
	return hits;
}
