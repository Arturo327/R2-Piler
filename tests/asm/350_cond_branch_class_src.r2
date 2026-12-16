var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

var gv : i64 = 0;
pub fn main () : i64 { var c : Caja = Caja(5); if (gv > 0) { sink(c.x); } else { sink(gv); } sink(gv); return hits; }