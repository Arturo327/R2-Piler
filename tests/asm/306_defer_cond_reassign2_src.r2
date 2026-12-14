var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

pub fn main() : i64 {
	var c : Caja = Caja(5);
	defer (c) d += 10;
	if (d == 0) { c = Caja(7); }
	var b : i64 = c.x;
	return d + b * 0;
}
