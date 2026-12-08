from "stdlib" import malloc, free;

var k : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { k = k * 10 + self.x; }
}

fn run (n : i64) : i64 {
	var s : i64 = 0;
	var o : ptr C = new C(1);
	for (var i : i64 = 0; i < n; i = i + 1) {
		var q : ptr C = new C(2);
		s = s + q.x;
		if (i == 1) { continue; }
		if (i == 3) { break; }
	}
	return s + o.x;
}

pub fn main () : i64 {
	return run(5) + k;
}
