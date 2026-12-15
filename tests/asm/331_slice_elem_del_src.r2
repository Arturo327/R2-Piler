import "core";
var hits : i64 = 0;
type PC = ptr Caja;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn del (s : PC[]) : void { delete s[0]; }
pub fn main () : i64 {
	var s : PC[] = new PC[1];
	s[0] = new Caja(5);
	del(s);
	return hits;
}
