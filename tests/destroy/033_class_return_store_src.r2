var p033_mark : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p033_mark = p033_mark * 10 + self.x; }
}

class H {
	c : C;
	init (self, v : i64) { self.c = C(v); }
}

struct S {
	c : C;
}

fn make (flag : i64) : C {
	var c : C = C(5);
	if (flag != 0) { defer (c) p033_mark = p033_mark * 10 + 9; }
	return c;
}

fn read_array () : i64 {
	arr a : C[2];
	a[0] = make(1);
	return a[0].x;
}

pub fn main () : i64 {
	var h : H = H(1);
	h.c = make(1);
	var t : i64 = h.c.x;
	h.c = make(0);
	var x : i64 = h.c.x;
	var s : S = {.c = C(1)};
	s.c = make(1);
	var y : i64 = s.c.x;
	var z : i64 = read_array();
	return x + y + z + t + p033_mark;
}
