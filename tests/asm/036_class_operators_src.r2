class f186_N {
	v : i64;
	init (self, v : i64) { self.v = v; }
	op + (self, b : f186_N) : f186_N { return f186_N(self.v + b.v); }
	op - (self) : f186_N { return f186_N(-self.v); }
	op ! (self) : i64 { return self.v == 0; }
	op & (self, b : f186_N) : f186_N { return f186_N(self.v & b.v); }
	op << (self, k : i64) : f186_N { return f186_N(self.v << k); }
	op ~ (self) : f186_N { return f186_N(~self.v); }
	op == (self, b : f186_N) : i64 { return self.v == b.v; }
}

pub fn f186_main() : i64 {
	var a : f186_N = f186_N(3);
	var b : f186_N = f186_N(5);
	var c : f186_N = a + b;
	var d : f186_N = -a;
	var e : f186_N = a & b;
	var f : f186_N = a << 2;
	var g : f186_N = ~a;
	var eq : i64 = a == b;
	return c.v + d.v + e.v + f.v + g.v + !eq;
}

extern fn malloc (n : u64) : ptr void;
extern fn free (p : ptr void) : void;

struct f187_S { a : i64; b : i64; }

class f187_H {
	s : f187_S;
	init (self) { self.s.a = 1; self.s.b = 2; }
	op [] (self, i : i64) : ptr f187_S { return $self.s + i; }
}

class f187_Mat {
	data : ptr i64;
	n : i64;
	init (self, n : i64) { self.n = n; self.data = malloc(72); }
	destroy (self) { free(self.data); }
	op [] (self, i : i64, j : i64) : ptr i64 {
		return self.data + i * self.n + j;
	}
}

pub fn f187_main() : i64 {
	var h : f187_H = f187_H();
	h[0].a = 2;
	h[0].b = 40;
	var m : f187_Mat = f187_Mat(3);
	m[1, 2] = 42;
	var x : i64 = m[1, 2];
	drop m;
	return h[0].a + h[0].b + x;
}

class f188_Fns {
	f : ptr fn(i64) : i64;
	init (self, f : ptr fn(i64) : i64) { self.f = f; }
	op [] (self, _i : i64) : ptr fn(i64) : i64 { return self.f; }
}

class f188_P {
	x : i64;
	init (self, x : i64) { self.x = x; }
	op [] (self, i : i64) : ptr void { return $self.x + i; }
}

fn f188_add1 (x : i64) : i64 { return x + 1; }

pub fn f188_main() : i64 {
	var t : f188_Fns = f188_Fns(f188_add1);
	var p : f188_P = f188_P(7);
	var q : ptr i64 = p[0] as ptr i64;
	return t[0](35) + @q;
}

class f189_P {
	x : i64;
	init (self, x : i64) { self.x = x; }
	fn add (self, b : f189_P) : i64 { return self.x + b.x + 100; }
	op + (self, b : f189_P) : f189_P { return f189_P(self.x + b.x); }
	op [] (self, i : i64) : ptr i64 { return $self.x + i; }
}

pub fn f189_main() : i64 {
	arr a : f189_P[3];
	a[0] = f189_P(4);
	a[1] = f189_P(5);
	a[2] = f189_P(6);
	var p : ptr f189_P = a;
	var q : ptr f189_P = p + 1;
	var sum : f189_P = a[1] + a[2];
	return (@q).x + p[1].x + sum.x + a[1].add(a[2]);
}

class f190_Box {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op = (self, b : f190_Box) : void { self.v = b.v + 1; }
}

class f190_Plain {
	v : i64;

	init (self, v : i64) { self.v = v; }
}

struct f190_Holder { b : f190_Box; }

var f190_g : f190_Box = f190_Box(10);
var f190_h : f190_Box = f190_g;

fn f190_make(v : i64) : f190_Box { return f190_Box(v); }

pub fn f190_main() : i64
{
	var one : f190_Box = f190_Box(1);
	var two : f190_Box = one;
	var three : f190_Box = two;
	var plain : f190_Plain = f190_Plain(7);
	var plain2 : f190_Plain = plain;
	var sum : i64 = one.v + two.v + three.v + plain.v + plain2.v;
	var s : f190_Holder = {.b = f190_Box(0)};
	var four : f190_Box = f190_make(3);

	three = two;
	s.b = three;
	arr list : f190_Box[2];
	list[1] = s.b;
	sum += three.v + s.b.v + list[1].v;
	f190_g = list[1];
	plain2 = plain;
	return sum + f190_g.v + f190_h.v + plain2.v + four.v;
}

class f191_V {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op + (self, b : f191_V) : f191_V { return f191_V(self.v + b.v); }
	op - (self, b : f191_V) : f191_V { return f191_V(self.v - b.v); }
	op += (self, b : f191_V) : void { self.v = self.v + b.v + 100; }
}

class f191_W {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op + (self, k : i64) : f191_W { return f191_W(self.v + k); }
	op * (self, k : i64) : f191_W { return f191_W(self.v * k); }
}

pub fn f191_main() : i64
{
	var a : f191_V = f191_V(5);
	var b : f191_V = f191_V(2);
	var w : f191_W = f191_W(3);

	a += b;
	a -= b;
	var sum : i64 = a.v + w.v;
	w *= 4;
	w += 3;
	return sum + w.v;
}

class f192_Counter {
	n : i64;

	init (self) { self.n = 0; }

	op ++ (self) : void { self.n = self.n + 2; }
	op -- (self) : void { self.n = self.n - 1; }
}

pub fn f192_main() : i64
{
	var c : f192_Counter = f192_Counter();
	var d : f192_Counter = f192_Counter();

	c++;
	c++;
	c--;
	arr list : f192_Counter[2];
	list[1] = f192_Counter();
	list[1]++;
	for (var i : i64 = 0; i < 3; i++) { d++; }
	return c.n + list[1].n + d.n;
}

class f193_Ne {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op != (self, z : i64) : i64 { return self.v != z; }
}

class f193_Eq {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op == (self, z : i64) : i64 { return self.v == z; }
}

class f193_Not {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op ! (self) : i64 { return self.v == 0; }
}

pub fn f193_main() : i64
{
	var n0 : f193_Ne = f193_Ne(0);
	var n1 : f193_Ne = f193_Ne(1);
	var e0 : f193_Eq = f193_Eq(0);
	var e5 : f193_Eq = f193_Eq(5);
	var q0 : f193_Not = f193_Not(0);
	var q7 : f193_Not = f193_Not(7);
	var r : i64 = 0;

	if (n1) r += 1;
	if (!n0) r += 2;
	if (!e0) r += 4;
	if (e5) r += 8;
	if (q7) r += 16;
	if (!q0) r += 32;
	if (n1 && q7) r += 64;
	if (n0 || e5) r += 128;
	while (n1) { r += 0; break; }
	while (n0) { r += 1000; }
	var t : i64 = e5 ? 0 : 100;
	return r + t;
}

class f194_P {
	v : i64;

	init (self, v : i64) { self.v = v; }

	op + (self, k : i64) : f194_P { return f194_P(self.v + k); }
	op * (self, k : i64) : f194_P { return f194_P(self.v * k); }
	op == (self, k : i64) : i64 { return self.v == k; }
	op != (self, k : i64) : i64 { return self.v != k; }
}

pub fn f194_main() : i64
{
	var p : f194_P = f194_P(10);
	var a : f194_P = 5 + p;
	var b : f194_P = 3 * p;
	var c : i64 = (10 == p) + (11 != p);
	return a.v + b.v + c;
}

class f195_Acc {
	at : i64;
	total : i64;

	init (self, at : i64, total : i64) { self.at = at; self.total = total; }

	priv op + (self, b : f195_Acc) : f195_Acc {
		return f195_Acc(self.at + b.at + 1000, 0);
	}

	priv op += (self, b : f195_Acc) : void { self.total = self.total + b.at + 1; }

	fn combine(self, b : f195_Acc) : f195_Acc { return @self + b; }

	fn merge(self, b : f195_Acc) : i64 {
		@self += b;
		return self.total;
	}
}

pub fn f195_main() : i64
{
	var c : f195_Acc = f195_Acc(1, 10);
	var d : f195_Acc = f195_Acc(2, 0);
	var u : f195_Acc = c.combine(d);
	var m : i64 = c.merge(d);
	return u.at + m;
}

class f199_P {
	x : i64;
	y : i8;
	init (self, x : i64, y : i8) { self.x = x; self.y = y; }
}

class f199_Q {
	v : i64;
	init (self, v : i64) { self.v = v; }
	op == (self, o : f199_Q) : i64 { return self.v == o.v; }
}

pub fn f199_main() : i64 {
	var a : f199_P = f199_P(3, 4);
	var b : f199_P = f199_P(3, 4);
	var c : f199_P = f199_P(3, 5);
	var q : f199_Q = f199_Q(7);
	var r : i64 = 0;
	if (a == b) r = r + 1;
	if (a != c) r = r + 2;
	if (a == c) r = r + 100;
	if (q != f199_Q(8)) r = r + 4;
	if (q == f199_Q(7)) r = r + 8;
	return r;
}

// Class operators and initializers overloaded by parameter type and arity.
class f213_N {
	v : i64;

	init (self) { self.v = 1; }
	init (self, v : i64) { self.v = v; }

	op + (self, b : f213_N) : f213_N { return f213_N(self.v + b.v); }
	op + (self, k : i64) : f213_N { return f213_N(self.v + k); }
	op - (self, k : i64) : f213_N { return f213_N(self.v - k); }
	op == (self, b : f213_N) : i64 { return self.v == b.v; }
	op == (self, k : i64) : i64 { return self.v == k; }
	op != (self, k : i64) : i64 { return self.v != k; }
	op += (self, b : f213_N) : void { self.v = self.v + b.v + 10; }
	op += (self, k : i64) : void { self.v = self.v + k; }
}

class f213_Mat {
	data : i64[6];

	init (self) {
		for (var i : i64 = 0; i < 6; i++) self.data[i] = i + 1;
	}

	op [] (self, i : i64) : ptr i64 { return $self.data[0] + i; }
	op [] (self, i : i64, j : i64) : ptr i64 {
		return $self.data[0] + i * 3 + j;
	}
}

pub fn f213_main () : i64 {
	var a : f213_N = f213_N(3);
	var b : f213_N = f213_N(4);
	var c : f213_N = a + b;
	var d : f213_N = a + 10;
	var e : f213_N = 2 + a;
	var f : f213_N = f213_N();
	var g : f213_N = a;
	var h : f213_N = f213_N(5);
	var m : f213_Mat = f213_Mat();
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

pub fn main() : i64 {
	if ((f186_main() & 255) != 15) { return 1; }
	if ((f187_main() & 255) != 84) { return 2; }
	if ((f188_main() & 255) != 43) { return 3; }
	if ((f189_main() & 255) != 132) { return 4; }
	if ((f190_main() & 255) != 60) { return 5; }
	if ((f191_main() & 255) != 123) { return 6; }
	if ((f192_main() & 255) != 11) { return 7; }
	if ((f193_main() & 255) != 255) { return 8; }
	if ((f194_main() & 255) != 47) { return 9; }
	if ((f195_main() & 255) != 248) { return 10; }
	if ((f199_main() & 255) != 15) { return 11; }
	if ((f213_main() & 255) != 82) { return 12; }
	return 0;
}
