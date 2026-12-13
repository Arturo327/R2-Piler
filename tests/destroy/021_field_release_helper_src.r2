import "core";
from "core" import malloc, free;

var dc : i64 = 0;
class Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 1; }
}
class Outer {
	p : ptr Inner;
	init (self) { self.p = new Inner(5); }
	fn cleanup (self) { delete self.p; }
	destroy (self) { self.cleanup(); }
}

pub fn main() : i64 {
	{
		var o : Outer = Outer();
		if (o.p.x != 5) { return 90; }
	}
	return dc * 10 + 5;
}
