import "core";

var d : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { d += self.x; }
}

var g1 : ptr Caja;
var g2 : ptr Caja;

pub fn main () : i64 {
	g1 = new Caja(3);
	g2 = g1;
	g1 = NULL;
	return g2.x;
}
