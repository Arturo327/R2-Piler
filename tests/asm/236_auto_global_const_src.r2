import "core";

pub class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { core::exit(self.x as i32); }
}

pub var g : const ptr C = new C(9);

pub fn main () : i64 {
	return 0;
}