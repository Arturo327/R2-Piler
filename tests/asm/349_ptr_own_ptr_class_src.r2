import "core";
from "core" import malloc;
var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

fn make () : ptr own ptr Caja { var pp : ptr ptr Caja = malloc(8) as ptr ptr Caja; @pp = new Caja(5); return pp; }
pub fn main () : i64 { var pp = make(); var e : ptr Caja = @pp; sink(e.x); return hits; }