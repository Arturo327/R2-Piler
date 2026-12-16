var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

fn two () : Caja, Caja { return Caja(3), Caja(4); }
pub fn main () : i64 { var a : Caja, b : Caja = two(); sink(a.x); sink(b.x); return hits; }