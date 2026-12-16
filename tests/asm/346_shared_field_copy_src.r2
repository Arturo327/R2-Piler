var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

struct H { c : Caja; }
pub fn main () : i64 { var h : H = {.c = Caja(5)}; var h2 : H = h; h2.c = Caja(7); sink(h2.c.x); sink(h.c.x); return hits; }