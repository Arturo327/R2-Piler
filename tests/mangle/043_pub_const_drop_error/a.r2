pub class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = 0; }
}

pub var g : const C = C(1);

pub fn main () : i64 {
	drop g;
	return 0;
}
