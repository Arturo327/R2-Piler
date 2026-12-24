class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; }
}

class S(B) {
	y : i64;
	init (self, x : i64, c : i64) {
		switch (c) {
		case (0) { super(x); }
		default { super(x + 1); }
		}
		self.y = c;
	}
}

class L(B) {
	y : i64;
	init (self, x : i64) {
		while (1) { super(x); break; }
		self.y = 2;
	}
}

class E(B) {
	y : i64;
	init (self, x : i64, c : i64) {
		if (c == 0) { super(x); } elif (c == 1) { super(x + 1); } else { super(x + 2); }
		self.y = c;
	}
}

pub fn main () : i64 {
	var s : S = S(3, 5);
	if (s.x != 4 || s.y != 5) return 1;
	var t : S = S(3, 0);
	if (t.x != 3 || t.y != 0) return 2;
	var l : L = L(7);
	if (l.x != 7 || l.y != 2) return 3;
	var e : E = E(3, 1);
	if (e.x != 4 || e.y != 1) return 4;
	var e2 : E = E(3, 9);
	if (e2.x != 5 || e2.y != 9) return 5;
	return 0;
}
