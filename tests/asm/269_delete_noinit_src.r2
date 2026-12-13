import "stdlib";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 10; }
}
pub fn main () : i64 {
	var p : ptr C = new C;
	delete p;
	var q : ptr C = new C(1);
	delete q;
	return dc;
}
