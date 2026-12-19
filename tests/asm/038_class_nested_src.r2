import "core";
from "core" import malloc, free;

var f291_dc : i64 = 0;
class f291_Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f291_dc += 1; }
}
class f291_Outer {
	inner : f291_Inner;
	init (self) { self.inner = f291_Inner(5); }
	destroy () { }
}

pub fn f291_main() : i64 {
	{
		var o : f291_Outer = f291_Outer();
		if (o.inner.x != 5) { return 90; }
	}
	return f291_dc * 10 + 5;
}


var f292_dc : i64 = 0;
class f292_Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f292_dc += 1; }
}
class f292_Outer {
	p : ptr f292_Inner;
	init (self) { self.p = new f292_Inner(5); }
	destroy () { }
}

pub fn f292_main() : i64 {
	{
		var o : f292_Outer = f292_Outer();
		if (o.p.x != 5) { return 90; }
	}
	return f292_dc * 10 + 5;
}


var f296_dc : i64 = 0;
class f296_Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f296_dc += 1; }
}
class f296_Outer {
	p : ptr f296_Inner;
	init (self) { self.p = new f296_Inner(5); }
	destroy () { }
}

pub fn f296_main() : i64 {
	{
		var o : ptr f296_Outer = new f296_Outer();
		if (o.p.x != 5) { return 90; }
	}
	return f296_dc * 10 + 5;
}


var f297_dc : i64 = 0;
class f297_Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f297_dc += 1; }
}
class f297_Outer {
	p : ptr f297_Inner;
	init (self) { self.p = new f297_Inner(5); }
	
	destroy (self) { delete self.p; }
}

pub fn f297_main() : i64 {
	{
		var o : ptr f297_Outer = new f297_Outer();
		if (o.p.x != 5) { return 90; }
	}
	return f297_dc * 10 + 5;
}

pub fn main() : i64 {
	if ((f291_main() & 255) != 15) { return 1; }
	if ((f292_main() & 255) != 15) { return 2; }
	if ((f296_main() & 255) != 15) { return 3; }
	if ((f297_main() & 255) != 15) { return 4; }
	return 0;
}
