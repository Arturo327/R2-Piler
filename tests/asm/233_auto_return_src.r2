from "stdlib" import malloc, free;

var destroys : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { destroys += self.x; }
}

fn make (v : i64) : ptr C {
	return new C(v);
}

pub fn main () : i64 {
	var p : ptr C = make(7);
	var r : i64 = p.x;
	delete p;
	return r + destroys * 10;
}