var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
	fn get (self) : i64 { return self.x; }
}

fn make () : C { return C(5); }

pub fn main () : i64 {
	var a : i64 = make().get();
	if (a != 5 || ev != 5) return 1;
	ev = ev * 10 + 1;
	if (ev != 51) return 2;
	ev = 0;
	var b : i64 = make().get();
	if (b != 5 || ev != 5) return 3;
	var c : i64 = make().get();
	if (c != 5 || ev != 55) return 4;
	ev = 0;
	var d : i64 = C(7).get();
	if (d != 7 || ev != 7) return 5;
	return 0;
}
