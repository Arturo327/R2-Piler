import "core";

extern fn _exit (code : i32) : void;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { _exit(self.x as i32); }
}

struct S { a : C; b : C; }

var g : S;

pub fn main () : i64 {
	g.b = C(2);
	g.a = C(1);
	return 0;
}
