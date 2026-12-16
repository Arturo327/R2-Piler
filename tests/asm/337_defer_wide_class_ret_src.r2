var hits : i64 = 0;
class Caja { x : i64; y : i64; init (self, v : i64) { self.x = v; self.y = v + 1; } destroy (self) { hits += self.x + self.y; } }
fn make () : Caja { var c : Caja = Caja(5); defer (c) hits += 100; return c; }
pub fn main () : i64 { var q : Caja = make(); return hits; }