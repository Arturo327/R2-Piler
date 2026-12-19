import "core";

var hits : i64 = 0;

class A {
	x : i64;
	init (self, x : i64) { self.x = x; }
	virtual fn f (self) : i64 { return self.x; }
	destroy (self) { self.x = self.x; hits = hits + 1; }
}

class B(A) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	fn f (self) : i64 { return self.x + self.y; }
	fn sum (self) : i64 { return self.x + self.y; }
	destroy (self) { self.y = self.y; hits = hits + 10; }
}

pub fn main () : i64 {
	var p : ptr B = new B(2, 3);
	var r : i64 = p.sum();
	delete p;
	var q : ptr B = new B(4, 5);
	var s : i64 = q.sum();
	delete q;
	return r + s + hits;
}
