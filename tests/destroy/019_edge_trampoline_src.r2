from "core" import malloc, free;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = 0; }
}

fn f (c : i64) : i64 {
	var p : ptr C = new C(1);
	var r : i64 = 0;
	if (c > 0) {
		r = p.x;
	}
	return r;
}

pub fn main () : i64 {
	var a : i64 = f(0);
	var b : i64 = f(1);
	return a + b;
}
