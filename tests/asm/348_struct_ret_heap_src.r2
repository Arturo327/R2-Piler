import "core";
var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }
fn sink (_v : i64) : void { }

struct S { p : ptr Caja; }
fn mk () : S { return ({.p = new Caja(6)} as S); }
pub fn main () : i64 { var s : S = mk(); sink(s.p.x); return hits; }