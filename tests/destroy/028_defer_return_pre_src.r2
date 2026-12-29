import "core";

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = self.x; }
}

fn make_ptr (flag : i64) : ptr C {
	var p : ptr C = new C(5);
	if (flag != 0) { defer (p) delete p; }
	return p;
}

fn make_val (flag : i64) : C {
	var c : C = C(5);
	if (flag != 0) { defer (c) { if (c.x == 0) { } } }
	return c;
}

fn make_pair (flag : i64) : ptr C, i64 {
	var p : ptr C = new C(7);
	if (flag != 0) { defer (p) delete p; }
	return p, 3;
}

pub fn main () : i64 {
	var p : ptr C = make_ptr(1);
	var v : C = make_val(1);
	var q : ptr C, n : i64 = make_pair(1);
	var r : i64 = p.x + v.x + q.x + n;
	delete p;
	delete q;
	return r - 20;
}
