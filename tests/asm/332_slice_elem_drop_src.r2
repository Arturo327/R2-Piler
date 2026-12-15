import "core";
var hits : i64 = 0;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn del (s : Caja[]) : void { drop s[0]; }
pub fn main () : i64 {
	var s : Caja[] = new Caja[1];
	s[0] = Caja(5);
	del(s);
	return hits;
}
