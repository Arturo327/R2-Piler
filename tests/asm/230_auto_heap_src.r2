from "stdlib" import malloc, free;

var destroys : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { destroys += self.x; }
}

pub fn main () : i64 {
	var p : ptr C = new C(3);
	var q : ptr C = new C(4);
	var r : i64 = p.x + q.x;
	return r + destroys * 10;
}