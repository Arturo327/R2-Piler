// Class operators and initializers overloaded by parameter type and arity.
class N {
	v : i64;

	init (self) { self.v = 1; }
	init (self, v : i64) { self.v = v; }

	op + (self, b : N) : N { return N(self.v + b.v); }
	op + (self, k : i64) : N { return N(self.v + k); }
	op - (self, k : i64) : N { return N(self.v - k); }
	op == (self, b : N) : i64 { return self.v == b.v; }
	op == (self, k : i64) : i64 { return self.v == k; }
	op != (self, k : i64) : i64 { return self.v != k; }
	op += (self, b : N) : void { self.v = self.v + b.v + 10; }
	op += (self, k : i64) : void { self.v = self.v + k; }
}

class Mat {
	data : i64[6];

	init (self) {
		for (var i : i64 = 0; i < 6; i++) self.data[i] = i + 1;
	}

	op [] (self, i : i64) : ptr i64 { return $self.data[0] + i; }
	op [] (self, i : i64, j : i64) : ptr i64 {
		return $self.data[0] + i * 3 + j;
	}
}

pub fn main () : i64 {
	var a : N = N(3);
	var b : N = N(4);
	var c : N = a + b;
	var d : N = a + 10;
	var e : N = 2 + a;
	var f : N = N();
	var g : N = a;
	var h : N = N(5);
	var m : Mat = Mat();
	var r : i64 = 0;

	g += b;
	h += 7;
	if (a == 3) r += 1;
	if (a != 0) r += 2;
	if (a == b) r += 4;
	if (10 == a) r += 8;
	r += a ? 16 : 0;
	if (!f) r += 32;
	return c.v + d.v + e.v + f.v + g.v + h.v + r + m[1] + m[1, 2];
}