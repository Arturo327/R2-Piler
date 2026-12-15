import "core";
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
var g : ptr C = NULL;
pub fn main () : i64 {
	var i : i64 = 0;
	while (i < 3) {
		g = new C(i + 1);
		i++;
	}
	var v : i64 = g.x;
	return dc + v * 0;
}
