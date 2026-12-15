import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
pub fn main () : i64 {
	var p : ptr C = new C(5);
	defer (p) drop p;
	p = new C(7);
	var v : i64 = p.x;
	return dc + v * 0;
}
