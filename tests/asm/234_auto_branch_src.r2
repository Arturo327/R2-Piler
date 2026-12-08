from "stdlib" import malloc, free;

var k : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { k = k * 10 + self.x; }
}

fn branch (c : i64) : i64 {
	var o : ptr C = new C(1);
	var r : i64 = 0;
	if (c > 0) {
		var a : ptr C = new C(2);
		r = a.x;
	} else {
		var b : ptr C = new C(3);
		r = b.x;
	}
	return r + o.x;
}

pub fn main () : i64 {
	var a : i64 = branch(1);
	var b : i64 = branch(0);
	return a + b + k;
}
