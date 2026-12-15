import "core";
var hits : i64 = 0;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn sinkall (rest : ...consume ptr Caja) : void {
	var i : i64 = 0;
	while (i < rest.len) {
		delete rest[i];
		i++;
	}
}
pub fn main () : i64 {
	sinkall(new Caja(5), new Caja(7));
	return hits;
}
