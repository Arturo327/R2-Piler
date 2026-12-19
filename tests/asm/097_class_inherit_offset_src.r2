var hits : i64 = 0;

class Base {
	a : i64;
	init (self, a : i64) { self.a = a; }
	fn get (self) : i64 { return self.a; }
	destroy (self) { self.a = self.a; hits = hits + 10; }
}

class Der(Base) {
	virtual fn speak (self) : i64 { return super.get() + 1; }
}

pub fn main () : i64 {
	var d : Der = Der(5);
	var p : ptr Der = $d;
	var r : i64 = p.speak() + p.get() + d.a;
	drop d;
	return r + hits;
}
