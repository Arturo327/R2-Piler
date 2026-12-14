var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

pub fn get() : i64 {
	var c : Caja = Caja(5);
	defer (c) d += 10;
	return c.x;
}
pub fn main() : i64 {
	var v : i64 = get();
	return d + v;
}
