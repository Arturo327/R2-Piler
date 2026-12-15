import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
fn make (flag : i64) : own(delete) ptr C {
	if (flag == 0) { return NULL; }
	return new C(6);
}
pub fn main () : i64 {
	var _p : ptr C = make(0);
	var q : ptr C = make(1);
	if (q != NULL) { return dc; }
	return 99;
}
