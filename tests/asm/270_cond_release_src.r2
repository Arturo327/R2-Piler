from "stdlib" import malloc, free;
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 1; }
}
fn maybe (c : i64, p : ptr C) : void {
	if (c != 0) { delete p; }
}
pub fn main () : i64 {
	var _a : ptr C = new C(1);
	var _b : ptr C = new C(2);
	maybe(0, _a);
	maybe(1, _b);
	return dc;
}
