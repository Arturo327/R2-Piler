import "core";
var hits : i64 = 0;
var gv : i64 = 1;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn make1 () : ptr Caja { return new Caja(5); }
fn make2 () : ptr Caja { return new Caja(7); }
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var fp : ptr fn() : ptr Caja = gv > 0 ? make1 : make2;
	var p : ptr Caja = fp();
	sink(p.x);
	return hits;
}
