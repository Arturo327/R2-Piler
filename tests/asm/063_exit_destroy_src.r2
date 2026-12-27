import "core";

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { core::exit(37); }
}

var _c : C = C(1);

pub fn main () : i64 {
	core::exit(3);
	return 0;
}
