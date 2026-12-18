import "core";

var hits : i64 = 0;
var gv : i64 = 1;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}

fn sink (_v : i64) : void { }

pub fn main () : i64 {
	var p : ptr Caja = new Caja(5);
	defer (p) hits += 100;
	if (gv > 0) {
		delete p;
	} else {
		sink(p.x);
	}
	sink(gv);
	return hits;
}
