var ndestroy : i64 = 0;
var nbody : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ndestroy = ndestroy + 1; }
}

pub fn main () : i64 {
	var i : i64 = 0;
	var c : C = C(9);
	while (i < 3) {
		c = C(1);
		defer (c) nbody = nbody + 1;
		i = i + 1;
	}
	var a : i64 = c.x;
	if (a != 1) return 1;
	if (ndestroy != 4) return 2;
	if (nbody != 3) return 3;
	return 0;
}
