import "core";
var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}
fn make() : ptr Caja {
	var p : ptr Caja = new Caja(5);
	// returned: the defer body becomes the releaser (own(synthetic)),
	// replacing the automatic destroy+free at the caller.
	defer (p) d += 10;
	return p;
}
pub fn main() : i64 {
	var p : ptr Caja = make();
	var a : i64 = p.x;
	return d + a;
}
