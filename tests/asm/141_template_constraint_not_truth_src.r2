class Ne {
	v : i64;
	init (self, v : i64) { self.v = v; }
	op != (self, z : i64) : i64 { return self.v != z; }
}

class Eq {
	v : i64;
	init (self, v : i64) { self.v = v; }
	op == (self, z : i64) : i64 { return self.v == z; }
}

fn truth<T: !> (x : T) : i64 { return !x; }

pub fn main () : i64 {
	var n0 : Ne = Ne(0);
	var n5 : Ne = Ne(5);
	if (truth(n0) != 1) return 1;
	if (truth(n5) != 0) return 2;
	var e0 : Eq = Eq(0);
	var e5 : Eq = Eq(5);
	if (truth(e0) != 1) return 3;
	if (truth(e5) != 0) return 4;
	return 0;
}
