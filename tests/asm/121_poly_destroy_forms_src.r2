import "core";

var ev : i64 = 0;

class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	virtual fn f (self) : i64 { return self.x; }
}

class D(B) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; ev = ev * 10 + 2; }
}

fn make () : ptr B { return new D(3, 4); }

pub fn main () : i64 {
	var p : ptr B = new D(3, 4);
	delete p;
	if (ev != 2) return 1;
	ev = 0;
	var q : ptr B = make();
	if (q.x != 3 || ev != 2) return 2;
	ev = 0;
	var r : ptr B = new D(3, 4);
	drop r;
	if (ev != 2) return 3;
	ev = 0;
	var s : ptr B = new D(3, 4);
	reset s(5);
	if (ev != 2 || s.x != 5) return 4;
	ev = 0;
	var t : ptr B = new B(6);
	drop t;
	if (ev != 0) return 5;
	return 0;
}
