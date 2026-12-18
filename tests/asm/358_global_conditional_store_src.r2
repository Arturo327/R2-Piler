import "core";

var d : i64 = 0;
var c : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { d += self.x; }
}

var g : ptr Caja;

pub fn main () : i64 {
	if (c != 0) { g = new Caja(3); }
	return d;
}
