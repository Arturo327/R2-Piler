var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
struct S { c : Caja; }
var g : S = {.c = Caja(5)};
pub fn main () : i64 { return g.c.x; }