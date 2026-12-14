var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

pub fn main() : i64 {
	var c : Caja = Caja(5);
	defer (c) { var t : i64 = c.x; d += t; }
	var a : i64 = c.x;
	return d + a;
}
