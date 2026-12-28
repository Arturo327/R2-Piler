var p133_ev : i64 = 0;

fn p133_add (v : i64) : void { p133_ev = p133_ev * 10 + v; }

class p133_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p133_ev = p133_ev * 10 + self.x; }
}

class p133_H {
	c : p133_C;
	init (self, v : i64) { self.c = p133_C(v); }
}

class p133_H2 {
	z : i64;
	c : p133_C;
	init (self, v : i64) { self.z = 7; self.c = p133_C(v); }
}

struct p133_S {
	c : p133_C;
}

fn p133_make (flag : i64) : p133_C {
	var c : p133_C = p133_C(5);
	if (flag != 0) { defer (c) p133_add(9); }
	return c;
}

fn p133_run_field0 () : i64 {
	p133_ev = 0;
	var h : p133_H = p133_H(1);
	h.c = p133_make(1);
	if (p133_ev != 1) return 1;
	var x : i64 = h.c.x;
	if (x != 5) return 2;
	h.c = p133_make(0);
	if (p133_ev != 195) return 3;
	var y : i64 = h.c.x;
	if (y != 5) return 4;
	return 0;
}

fn p133_run_field1 () : i64 {
	p133_ev = 0;
	var h : p133_H2 = p133_H2(1);
	h.c = p133_make(1);
	if (p133_ev != 1 || h.z != 7) return 1;
	var x : i64 = h.c.x;
	if (x != 5) return 2;
	h.c = p133_make(0);
	if (p133_ev != 195) return 3;
	var y : i64 = h.c.x;
	if (y != 5) return 4;
	return 0;
}

fn p133_run_struct () : i64 {
	p133_ev = 0;
	var s : p133_S = {.c = p133_C(1)};
	s.c = p133_make(1);
	if (p133_ev != 1) return 1;
	var x : i64 = s.c.x;
	if (x != 5) return 2;
	s.c = p133_make(0);
	if (p133_ev != 195) return 3;
	var y : i64 = s.c.x;
	if (y != 5) return 4;
	return 0;
}

fn p133_run_array () : i64 {
	p133_ev = 0;
	{
		arr a : p133_C[2];
		a[0] = p133_make(1);
		if (p133_ev != 0) return 1;
		var x : i64 = a[0].x;
		if (x != 5) return 2;
		a[0] = p133_make(0);
		if (p133_ev != 95) return 3;
		var y : i64 = a[0].x;
		if (y != 5) return 4;
	}
	if (p133_ev != 955) return 5;
	return 0;
}

pub fn main () : i64 {
	if (p133_run_field0() != 0) return 1;
	if (p133_ev != 1955) return 2;
	if (p133_run_field1() != 0) return 3;
	if (p133_ev != 1955) return 4;
	if (p133_run_struct() != 0) return 5;
	if (p133_ev != 1955) return 6;
	if (p133_run_array() != 0) return 7;
	return 0;
}
