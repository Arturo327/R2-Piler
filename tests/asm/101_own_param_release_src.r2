import "core";

var hits : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

fn sink (_p : own ptr C) { }

fn take (p : own ptr C) : i64 {
	return p.x;
}

fn give (p : own ptr C) : ptr C {
	return p;
}

pub fn main () : i64 {
	sink(new C(1));
	if (hits != 1) return 1;
	var s : i64 = take(new C(2));
	if (s != 2) return 2;
	if (hits != 11) return 3;
	var q : ptr C = give(new C(3));
	var r : i64 = q.x;
	if (r != 3) return 4;
	if (hits != 111) return 5;
	return 0;
}
