import "core";
var d : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { d += self.x; } }
fn p1 (p : ptr Caja) : ptr Caja { defer (p) d = d * 10 + 1; return p; }
fn p2 (p : ptr Caja) : ptr Caja { defer (p) d = d * 10 + 2; return p; }
pub fn main () : i64 {
	var p : ptr Caja = new Caja(5);
	var q : ptr Caja = p2(p1(p));
	delete q;
	return d;
}
