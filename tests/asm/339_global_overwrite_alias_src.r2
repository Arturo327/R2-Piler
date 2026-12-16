import "core";
var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

var g : ptr Caja;
pub fn main () : i64 {
	g = new Caja(3);
	var p : ptr Caja = g;
	g = new Caja(4);
	sink(p.x);
	return p.x;
}