class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	op = (self, o : B) : void { self.x = o.x + 1; }
}

class D(B) {
	y : i64;
	init (self, x : i64, y : i64) {
		super(x);
		self.y = y;
	}
}

pub fn main () : i64 {
	var a : D = D(1, 2);
	var b : D = D(3, 4);
	a = b;
	return a.x == 4 && a.y == 4 ? 0 : 1;
}
