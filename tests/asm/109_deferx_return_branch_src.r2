import "core";
var events : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { events = events * 10 + self.x; }
}

fn fptr (q : i64) : i64 {
	var p : ptr C = new C(5);
	defer (p) events = events * 10 + 9;
	if (q != 0) { return p.x; }
	return 2;
}

fn fval (q : i64) : i64 {
	var c : C = C(5);
	defer (c) events = events * 10 + 9;
	if (q != 0) { return c.x; }
	return 2;
}

pub fn main () : i64 {
	events = 0;
	if (fptr(0) != 2) return 1;
	if (events != 95) return 2;
	events = 0;
	if (fptr(1) != 5) return 3;
	if (events != 95) return 4;
	events = 0;
	if (fval(0) != 2) return 5;
	if (events != 95) return 6;
	events = 0;
	if (fval(1) != 5) return 7;
	if (events != 95) return 8;
	return 0;
}
