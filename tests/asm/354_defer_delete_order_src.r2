import "core";

var seq : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { seq = seq * 10 + self.x; }
}

pub fn main () : i64 {
	var p : ptr Caja = new Caja(1);
	defer (p) seq = seq * 10 + 2;
	delete p;
	return seq;
}
