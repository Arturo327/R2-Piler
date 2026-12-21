var hits : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits + 1; }
}

fn f (flag : i64) : i64 {
	var d : C = C(3);
	var s : i64 = d.x;
	var h : i64 = hits;
	if (flag != 0) { return h * 10 + s; }
	return h * 100 + s;
}

fn g (a : i64, b : i64) : i64 {
	var d : C = C(4);
	var s : i64 = d.x;
	if (a != 0 && b != 0) { return hits * 10 + s; }
	return hits * 100 + s;
}

pub fn main () : i64 {
	var a : i64 = f(0);
	if (a != 103) return 1;
	var b : i64 = f(1);
	if (b != 23) return 2;
	if (hits != 2) return 3;
	var c : i64 = g(0, 1);
	if (c != 304) return 4;
	var e : i64 = g(1, 0);
	if (e != 404) return 5;
	if (hits != 4) return 6;
	return 0;
}
