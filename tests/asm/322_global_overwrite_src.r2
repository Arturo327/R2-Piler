import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
var _g : ptr C;
pub fn main () : i64 {
	_g = new C(3);
	_g = new C(4);
	return dc;
}
