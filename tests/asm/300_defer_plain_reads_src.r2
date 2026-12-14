var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

fn f() : i64 {
	var c : Caja = Caja(5);
	defer d += c.x;
	return c.x;
}
pub fn main() : i64 {
	var v : i64 = f();
	return d + v * 0;
}
