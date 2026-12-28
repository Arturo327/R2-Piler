import "core";

var p030_d : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p030_d += self.x; }
}

struct S {
	c : C;
	p : ptr C;
}

var g : S = {.c = C(1), .p = new C(10)};

pub fn main () : i64 {
	g.c = C(2);
	g.p = NULL;
	return p030_d;
}
