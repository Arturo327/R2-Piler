import "core";
var hits : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { hits += self.x; } }

type PC = ptr Caja;
fn del (s : PC[]) : void { delete s[0]; }
fn make () : PC[] { var s : PC[] = new PC[1]; s[0] = new Caja(5); return s; }
pub fn main () : i64 { var s : PC[] = make(); del(s); delete s; return hits; }