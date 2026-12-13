import "core";
from "core" import malloc, free;

var dc : i64 = 0;
class Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 1; }
}
class Outer {
	inner : Inner;
	init (self) { self.inner = Inner(5); }
	destroy () { }
}

pub fn main() : i64 {
	{
		var o : Outer = Outer();
		if (o.inner.x != 5) { return 90; }
	}
	return dc * 10 + 5;
}
