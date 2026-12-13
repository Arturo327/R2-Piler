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
	
	destroy (self) { delete self.p; }
}

pub fn main() : i64 {
	{
		var o : ptr Outer = new Outer();
		if (o.p.x != 5) { return 90; }
	}
	return dc * 10 + 5;
}
