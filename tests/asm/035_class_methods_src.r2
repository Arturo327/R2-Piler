class f179_Caja {
	x : i64;

	init (self, x : i64) { self.x = x; }

	priv fn base(self) : i64 { return self.x; }

	fn add(self, v : i64) : void { self.x = base(self) + v; }

	fn get(self) : i64 { return self.x; }

	fn twice(a : i64) : i64 { return a * 2; }
}

fn f179_make(n : i64) : f179_Caja { return f179_Caja(n); }

pub fn f179_main() : i64
{
	var c : f179_Caja = f179_Caja(1);
	c.add(4);
	var p : ptr f179_Caja = $c;
	p.add(2);
	var t : i64 = f179_make(3).get();
	return c.get() + t + p.twice(5) + f179_Caja::twice(1);
}

class f180_N {
	me : ptr f180_N;
	x : i64;
	init (self, x : i64) { self.me = self; self.x = x; }
	fn get(self) : i64 { return self.x; }
}

struct f180_Box { n : f180_N; tag : i64; }

var f180_g : f180_N = f180_N(10);

fn f180_make(n : i64) : f180_N { return f180_N(n); }

pub fn f180_main() : i64 {
	var a : f180_N = f180_N(1);
	static var s : f180_N = f180_N(2);
	arr arrs : f180_N[2] = {f180_N(3), f180_N(4)};
	var box : f180_Box = {.n = f180_N(5), .tag = 6};

	if (a.me != $a || a.get() != 1) return 1;
	if (f180_g.me != $f180_g || f180_g.get() != 10) return 2;
	if (s.me != $s || s.get() != 2) return 3;
	if (arrs[0].me != $arrs[0] || arrs[1].get() != 4) return 4;
	if (box.n.me != $box.n || box.n.get() != 5) return 5;

	var m : f180_N = f180_make(7);

	if (m.get() != 7) return 6;
	return a.get() + f180_g.get() + s.get() + arrs[1].get() + box.n.get() + m.get() - 29;
}

from "core" import malloc, free;

class f181_P {
	x : i64;
	init (self, x : i64) { self.x = x; }
	fn get(self) : i64 { return self.x; }
}

type f181_A = f181_P;

pub fn f181_main() : i64 {
	var p : ptr f181_P = new f181_P(5);
	if (p.get() != 5) return 1;
	var q : ptr f181_P = new f181_P;
	q.x = 6;
	if (q.get() != 6) return 2;
	var r : ptr f181_A = new f181_A(7);
	if (r.get() != 7) return 3;
	var s : ptr f181_P = new(malloc(sizeof(f181_P))) f181_P(8);
	if (s.get() != 8) return 4;
	var t : f181_P = f181_A(9);
	if (t.get() != 9) return 5;

	delete p;
	delete q;
	delete r;
	delete(free) s;
	return 0;
}

class f182_D {
	a : i64;
	b : i64;
	init (self, a : i64 = 1, b : i64 = 2) { self.a = a; self.b = b; }
	fn sum(self) : i64 { return self.a + self.b; }
}

class f182_V {
	n : i64;
	init (self, rest : ...i64) {
		self.n = 0;
		for (var i : rest) { self.n += rest[i]; }
	}
}

class f182_R {
	v : i64;
	init (self, x : &i64) { self.v = x; x += 1; }
}

struct f182_S { d : f182_D; tag : i64; }

pub fn f182_main() : i64 {
	var a : f182_D = f182_D();
	if (a.sum() != 3) return 1;
	var b : f182_D = f182_D(b = 9);
	if (b.sum() != 10) return 2;
	var v : f182_V = f182_V(1, 2, 3);
	if (v.n != 6) return 3;
	arr xs : i64[3] = {4, 5, 6};
	var w : f182_V = f182_V(xs...);
	if (w.n != 15) return 4;
	var n : i64 = 10;
	var r : f182_R = f182_R(n);
	if (n != 11 || r.v != 10) return 5;
	var c : f182_D = (a.a != 0) ? f182_D(5) : f182_D(6);
	if (c.sum() != 7) return 6;
	var s : f182_S = {.d = f182_D(7, 8), .tag = 1};
	if (s.d.sum() + s.tag != 16) return 7;
	arr ds : f182_D[2] = {f182_D(1), f182_D(2)};
	if (ds[1].sum() != 4) return 8;
	return 0;
}

class f198_C {
    x : i64;
    init (self, v : i64) { self.x = v; }
    destroy () { }
}

pub fn f198_main() : i64 {
    var c : f198_C = f198_C(7);
    drop c;
    reset c(9);
    return c.x;
}

class f200_C {
	v : i64;
	init (self, v : i64) { self.v = v; }
	fn inc(self) { self.v = self.v + 1; return; }
	fn add(self, n : i64) { self.v = self.v + n; }
	priv fn twice(self) { self.v = self.v * 2; }
	fn six(self) { self.twice(); self.v = self.v + 3; }
	fn get(self) : i64 { return self.v; }
}

pub fn f200_main() : i64 {
	var c : f200_C = f200_C(1);
	c.inc().add(2).inc().six();
	return c.get();
}

pub fn main() : i64 {
	if ((f179_main() & 255) != 22) { return 1; }
	if ((f180_main() & 255) != 0) { return 2; }
	if ((f181_main() & 255) != 0) { return 3; }
	if ((f182_main() & 255) != 0) { return 4; }
	if ((f198_main() & 255) != 9) { return 5; }
	if ((f200_main() & 255) != 13) { return 6; }
	return 0;
}
