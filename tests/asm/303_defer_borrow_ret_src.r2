var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

fn use(p : ptr Caja) : i64 {
	defer (p) d += 10;
	return p.x;
}
pub fn main() : i64 {
	var c : Caja = Caja(5);
	var a : i64 = use($c);
	return d + a;
}
