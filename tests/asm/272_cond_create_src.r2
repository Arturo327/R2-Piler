from "stdlib" import malloc, free;
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 1; }
}
fn pick (v : i64) : i64 { return v; }
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var p : ptr C = NULL;
	if (pick(1) != 0) { p = new C(1); }
	sink(p != NULL ? p.x : 0);
	var q : ptr C = pick(0) != 0 ? new C(2) : NULL;
	sink(q != NULL ? q.x : 0);
	var s : ptr C = pick(1) != 0 ? new C(3) : NULL;
	sink(s != NULL ? s.x : 0);
	return dc;
}
