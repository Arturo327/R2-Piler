import "core";
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { if (self.x == 7) core::exit(37); }
}
var _g : ptr Caja = new Caja(7);
fn readx () : i64 { return _g.x; }
pub fn main () : i64 {
	var a : i64 = readx();
	return a * 0 + 3;
}
