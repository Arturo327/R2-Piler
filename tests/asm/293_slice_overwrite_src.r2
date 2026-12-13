import "core";
from "core" import malloc, free;

var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 1; }
}

pub fn main() : i64 {
	var s : C[] = new C[2];
	s[0] = C(1);
	s[1] = C(2);
	s = new C[1];
	s[0] = C(3);
	return dc;
}
