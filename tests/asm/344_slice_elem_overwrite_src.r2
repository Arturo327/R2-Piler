import "core";
var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

pub fn main () : i64 { var s : Caja[] = new Caja[2]; s[0] = Caja(1); s[1] = Caja(2); s[0] = Caja(4); sink(s[0].x); sink(s[1].x); return hits; }