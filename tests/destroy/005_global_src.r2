import "stdlib";

pub class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = 0; }
}

pub var g : const ptr C = new C(1);
var private_p : ptr C = new C(2);

pub fn main () : i64 {
	return g.x + private_p.x;
}
