import "core";

var hits : i64 = 0;

class B0 {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

class D0(B0) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	virtual fn f (self) : i64 { return self.x + self.y; }
	destroy (self) { self.y = self.y; hits = hits * 10 + 2; }
}

class PB {
	x : i64;
	init (self, x : i64) { self.x = x; }
	virtual fn f (self) : i64 { return self.x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

class PD(PB) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	fn f (self) : i64 { return self.y; }
	destroy (self) { self.y = self.y; hits = hits * 10 + 2; }
}

fn make_d0 () : ptr B0 { return new D0(3, 4); }

fn mix (flag : i64) : ptr PB {
	if (flag != 0) return new PD(3, 4);
	return new PB(5);
}

pub fn main () : i64 {
	var p : ptr B0 = make_d0();
	var r : i64 = p.x;
	if (r != 3) return 1;
	if (hits != 21) return 2;
	hits = 0;
	var z : ptr B0 = new D0(1, 2);
	delete z;
	if (hits != 21) return 3;
	hits = 0;
	var q : ptr PB = new PD(3, 4);
	if (q.f() != 4) return 4;
	if (hits != 21) return 5;
	hits = 0;
	var m : ptr PB = mix(1);
	if (m.f() != 4) return 6;
	if (hits != 21) return 7;
	hits = 0;
	var n : ptr PB = mix(0);
	if (n.f() != 5) return 8;
	if (hits != 1) return 9;
	hits = 0;
	var d : ptr PB = mix(1);
	if (d.f() != 4) return 10;
	delete d;
	if (hits != 21) return 11;
	return 0;
}
