var hits : i64 = 0;
class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var i : i64 = 0;
	var c : Caja = Caja(1);
	while (i < 3) {
		var c2 : Caja = c;
		sink(c2.x);
		i++;
	}
	sink(c.x);
	return hits;
}
