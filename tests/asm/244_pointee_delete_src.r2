from "stdlib" import malloc, free;

var g : i64 = 0;

pub class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { g += self.x; }
}

pub fn make () : ptr own C {
	return new C(5);
}

pub fn main () : i64 {
	var p : ptr C = make();
	var r : i64 = p.x;
	return r + g - 10;
}
