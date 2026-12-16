var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

struct H { c : Caja; }
pub fn main () : i64 { var h : H; h.c = Caja(1); h.c = Caja(2); sink(h.c.x); return hits; }