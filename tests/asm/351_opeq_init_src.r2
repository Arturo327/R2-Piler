var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

class C2 { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } op = (self, b : C2) : void { self.x = b.x + 100; } }
pub fn main () : i64 { var b : C2 = C2(2); var a : C2 = b; sink(a.x); return hits; }