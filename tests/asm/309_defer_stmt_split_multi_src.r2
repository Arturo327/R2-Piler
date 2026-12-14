var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

pub fn main() : i64 {
	var i : i64 = 0;
	while (i < 3) {
		var c : Caja = Caja(2);
		defer (c) d += 10;
		d +=
			c.x *
			0;
		i++;
	}
	return d;
}
