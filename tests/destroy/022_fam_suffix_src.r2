import "core";

extern fn obj4free (p : ptr void) : void;

var d : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { d += self.x; }
}

pub fn main() : i64 {
	var p : ptr C = new C(5);
	obj4free(p as ptr void);
	return d;
}
