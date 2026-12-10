import "stdlib";

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { stdlib::exit(self.x as i32); }
}

var p : ptr C = new C(4);

pub fn main () : i64 {
	return p.x;
}