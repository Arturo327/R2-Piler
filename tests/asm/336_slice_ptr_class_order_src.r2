import "core";
var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

type PC = ptr Caja;
fn gx (p : ptr Caja) : i64 { return p.x; }
pub fn main () : i64 {
	var s : PC[] = new PC[2];
	s[0] = new Caja(5);
	s[1] = new Caja(7);
	sink(gx(s[0]));
	sink(gx(s[1]));
	return hits;
}