import "core";

var p135_ev : i64 = 0;

fn p135_add (v : i64) : void { p135_ev = p135_ev * 10 + v; }

class p135_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p135_ev = p135_ev * 10 + self.x; }
}

class p135_H {
	c : p135_C;
	init (self, v : i64) { self.c = p135_C(v); }
}

struct p135_S {
	p : ptr p135_C;
}

fn p135_run_ptr_field () : i64 {
	p135_ev = 0;
	var s : p135_S = {.p = new p135_C(1)};
	var ps : ptr p135_S = $s;

	defer (ps.p) p135_add(9);
	ps.p = new p135_C(2);
	var mid : i64 = p135_ev;
	var x : i64 = ps.p.x;
	ps.p = NULL;
	return (mid == 91 && x == 2) ? 0 : 1;
}

fn p135_run_class_field () : i64 {
	p135_ev = 0;
	var h : p135_H = p135_H(1);

	defer (h.c) p135_add(9);
	h.c = p135_C(2);
	var mid : i64 = p135_ev;
	var x : i64 = h.c.x;
	return (mid == 91 && x == 2) ? 0 : 1;
}

pub fn main () : i64 {
	if (p135_run_ptr_field() != 0) return 1;
	if (p135_ev != 912) return 2;
	if (p135_run_class_field() != 0) return 3;
	if (p135_ev != 912) return 4;
	return 0;
}
