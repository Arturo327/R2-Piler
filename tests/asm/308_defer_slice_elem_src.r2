import "core";
var d : i64 = 0;
class Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { d += self.x; }
}

pub fn main() : i64 {
	var s : Caja[] = new Caja[2];
	s[0] = Caja(3);
	s[1] = Caja(4);
	defer (s[0]) d += s[0].x;
	var a : i64 = s[0].x + s[1].x;
	return d + a * 0;
}
