import "core";
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { if (self.x == 7) core::exit(37); }
}
var _g : ptr Caja;
pub fn main () : i64 {
	_g = new Caja(7);
	var a : i64 = _g.x;
	core::exit(3);
	return a;
}
