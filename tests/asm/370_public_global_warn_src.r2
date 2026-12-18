import "core";

var d : i64 = 0;

pub class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { d += self.x; }
}

pub var g : ptr Caja;
pub var _h : ptr Caja;

pub fn main () : i64 {
	g = new Caja(3);
	_h = new Caja(4);
	return d;
}
