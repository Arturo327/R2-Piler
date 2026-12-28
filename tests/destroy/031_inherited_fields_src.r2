var p031_sum : i64 = 0;
var p031_cnt : i64 = 0;
var p031_bodies : i64 = 0;

class Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p031_sum += self.x; p031_cnt += 1; }
}

class Base {
	a : Inner;
	init (self) { self.a = Inner(1); }
	destroy () { p031_bodies = p031_bodies * 10 + 8; }
}

class Der(Base) {
	b : Inner;
	init (self) { super(); self.b = Inner(2); }
	destroy () { p031_bodies = p031_bodies * 10 + 9; }
}

class Outer {
	a : Inner;
	b : Inner;
	init (self) { self.a = Inner(1); self.b = Inner(2); }
	destroy () { p031_bodies = p031_bodies * 10 + 7; }
}

pub fn main () : i64 {
	var d : Der = Der();
	drop d;
	var o : Outer = Outer();
	drop o;
	return p031_sum + p031_cnt + p031_bodies;
}
