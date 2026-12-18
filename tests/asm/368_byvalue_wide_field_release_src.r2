import "core";

var d : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { d += self.x; }
}

struct S { a : ptr Caja; b : ptr Caja; }

fn take (s : S) : i64 {
	delete s.b;
	return 1;
}

pub fn main () : i64 {
	var s : S = {.a = new Caja(3), .b = new Caja(4)};
	var r : i64 = take(s);
	return d + r;
}
