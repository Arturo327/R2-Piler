var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

pub fn main () : i64 { var a : Caja; var b : Caja; a = b = Caja(5); sink(a.x); sink(b.x); return hits; }