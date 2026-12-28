import "core";

var p029_mark : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p029_mark = p029_mark * 10 + self.x; }
}

struct S {
	p : ptr C;
}

class H {
	c : C;
	init (self, v : i64) { self.c = C(v); }
}

pub fn main () : i64 {
	var s : S = {.p = new C(1)};
	var ps : ptr S = $s;

	defer (ps.p) p029_mark = p029_mark * 10 + 9;
	ps.p = new C(2);
	var x : i64 = ps.p.x;
	ps.p = NULL;
	var h : H = H(1);
	defer (h.c) p029_mark = p029_mark * 10 + 8;
	h.c = C(2);
	var y : i64 = h.c.x;
	return p029_mark + x + y - 4;
}
