class V {
	x : i64;
	init (self, x : i64) { self.x = x; }
	virtual fn f (self) : i64 { return self.x; }
	fn f (self, k : i64) : i64 { return self.x + k; }
	op + (self, b : V) : V { return V(self.x + b.x); }
}

class W(V) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	fn f (self) : i64 { return super.f() * 10; }
}

pub fn main () : i64 {
	var w : W = W(3, 4);
	var v : V = V(2);
	var z : V = w + v;
	var p : ptr V = $w;
	return z.x + w.f() + w.f(5) + p.f() + w.x + w.y;
}
