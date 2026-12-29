import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
fn maybe_free (p : ptr i64, flag : i64) : void {
	if (flag != 0) { core::free(p); }
}
fn maybe_drop (p : ptr C, flag : i64) : void {
	var _q : ptr C = p;
	if (flag != 0) { drop _q; }
}
pub fn main () : i64 {
	maybe_free(NULL, 0);
	maybe_drop(NULL, 0);
	return 0;
}
