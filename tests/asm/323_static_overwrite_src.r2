import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
fn get (v : i64) : i64 {
	static var p : ptr C;
	p = new C(v);
	return p.x;
}
pub fn main () : i64 {
	var a : i64 = get(3);
	var b : i64 = get(4);
	return dc + a * 0 + b * 0;
}
