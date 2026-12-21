class Base {
	a : i64;
	init (self, a : i64) { self.a = a; }
}

class Der(Base) {
	b : i64;
	virtual fn ping (self) : i64 { return self.a + self.b; }
}

pub fn main () : i64 {
	var d : Der = Der(2);
	d.b = 3;
	return d.ping() - 5;
}
