var hits : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}

fn make () : Caja {
	var c : Caja = Caja(5);
	defer (c) hits += 100;
	return c;
}

pub fn main () : i64 {
	var q : Caja = make();
	var v : i64 = q.x;
	return hits + v - 5;
}
