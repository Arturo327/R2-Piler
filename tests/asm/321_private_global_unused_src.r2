import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
var _g : ptr C = new C(5);
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	sink(1);
	return dc;
}
