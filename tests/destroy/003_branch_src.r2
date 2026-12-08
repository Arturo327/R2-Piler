from "stdlib" import malloc, free;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = 0; }
}

fn both (c : i64) : i64 {
	var p : ptr C = new C(1);
	var r : i64 = 0;
	if (c > 0) {
		r = p.x;
	} else {
		r = p.x + 1;
	}
	return r + p.x;
}

fn just_then (c : i64) : i64 {
	var r : i64 = 0;
	if (c > 0) {
		var q : ptr C = new C(2);
		r = q.x;
	}
	return r;
}

pub fn main () : i64 {
	return both(1) + just_then(1);
}
