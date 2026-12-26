import "core";

var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
}

struct S { p : ptr C; }

fn f (flag : i64) : i64 {
	var s : S = {.p = new C(5)};
	defer (s.p) ev = ev * 10 + 9;
	if (flag != 0) { s.p = new C(7); }
	var a : i64 = s.p.x;
	return a;
}

pub fn main () : i64 {
	if (f(0) != 5 || ev != 95) return 1;
	ev = 0;
	if (f(1) != 7 || ev != 957) return 2;
	return 0;
}
