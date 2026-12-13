from "stdlib" import malloc, free;
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
fn pick (v : i64) : i64 { return v; }
fn sink (_v : i64) : void { }
fn f (c : i64) : i64 {
	var p : ptr C = new C(1);
	sink(p.x);
	if (pick(c) != 0) { return 1; }
	return 2;
}
pub fn main () : i64 {
	f(1);
	f(0);
	return dc;
}
