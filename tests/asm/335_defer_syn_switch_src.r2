import "core";
var hits : i64 = 0;
var gv : i64 = 3;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn f (v : i64) : ptr Caja {
	var p : ptr Caja = new Caja(v);
	defer (p) {
		switch (gv) {
			case (0) { hits += 100; }
			case (1) { hits += 101; }
			case (2) { hits += 102; }
			case (3) { hits += 10; }
			case (4) { hits += 104; }
			case (5) { hits += 105; }
			case (6) { hits += 106; }
			case (7) { hits += 107; }
			default { hits += 108; }
		}
	}
	return p;
}
pub fn main () : i64 {
	var p : ptr Caja = f(3);
	var a : i64 = p.x;
	return hits + a * 0;
}
