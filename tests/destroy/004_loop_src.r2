from "stdlib" import malloc, free;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = 0; }
}

fn body (n : i64) : i64 {
	var s : i64 = 0;
	var o : ptr C = new C(1);
	while (n > 0) {
		var q : ptr C = new C(2);
		s = s + q.x;
		n = n - 1;
	}
	return s + o.x;
}

fn exits (n : i64) : i64 {
	var s : i64 = 0;
	for (var i : i64 = 0; i < n; i = i + 1) {
		var q : ptr C = new C(3);
		s = s + q.x;
		if (i == 1) { continue; }
		if (i == 3) { break; }
	}
	return s;
}

pub fn main () : i64 {
	return body(2) + exits(5);
}
