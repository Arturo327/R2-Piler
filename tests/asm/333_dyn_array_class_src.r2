import "core";
var hits : i64 = 0;
var gv : i64 = 1;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	{
		arr a : Caja[2] = {Caja(1), Caja(2)};
		a[gv] = Caja(3);
		a[0] = Caja(4);
		sink(a[0].x);
		sink(a[1].x);
	}
	return hits;
}
