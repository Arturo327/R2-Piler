var hits : i64 = 0;

class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

class D(B) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; hits = hits * 10 + 2; }
}

fn direct () : i64 {
	hits = 0;
	var d : D = D(3, 4);
	var p : ptr B = $d;
	drop p;
	if (hits != 21) return 1;
	if (d.x != 3) return 2;
	return 0;
}

fn deferred () : i64 {
	hits = 0;
	var d : D = D(3, 4);
	var p : ptr B = $d;
	defer drop p;
	return d.x;
}

pub fn main () : i64 {
	if (direct() != 0) return 1;
	if (deferred() != 3) return 2;
	if (hits != 21) return 3;
	return 0;
}
