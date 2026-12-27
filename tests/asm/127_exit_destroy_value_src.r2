import "core";

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { core::exit(self.x as i32); }
}

var _c : C = C(37);

pub fn main () : i64 {
	core::exit(3);
	return 0;
}
