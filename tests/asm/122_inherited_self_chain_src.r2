class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	fn m (self) { self.x = self.x + 1; }
}

class D(B) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	fn onlyd (self) : i64 { return self.y; }
}

pub fn main () : i64 {
	var d : D = D(3, 4);
	var a : i64 = d.m().onlyd();
	if (a != 4 || d.x != 4) return 1;
	var p : ptr D = $d;
	var b : i64 = p.m().onlyd();
	if (b != 4 || d.x != 5) return 2;
	return 0;
}
