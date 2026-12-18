import "core";

var d : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { d += self.x; }
}

var g : ptr Caja;

pub fn main () : i64 {
	g = new Caja(3);
	g = NULL;
	g = new Caja(4);
	return d;
}
