import "core";
var nd : i64 = 0;
var nbody : i64 = 0;
var events : i64 = 0;

class P {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = self.x; nd = nd + 1; events = events * 10 + 1; }
}

fn basic () : i64 {
	var i : i64 = 0;
	var p : ptr P = NULL;
	nd = 0;
	while (i < 3) {
		p = new P(1);
		i = i + 1;
	}
	var a : i64 = p.x;
	return nd * 10 + a;
}

fn with_defer () : i64 {
	var i : i64 = 0;
	var p : ptr P = NULL;
	nd = 0;
	nbody = 0;
	while (i < 3) {
		p = new P(1);
		defer (p) nbody = nbody + 1;
		i = i + 1;
	}
	var a : i64 = p.x;
	if (nbody != 3) return 99;
	return nd * 10 + a;
}

fn with_init () : i64 {
	var i : i64 = 0;
	var p : ptr P = new P(9);
	nd = 0;
	while (i < 3) {
		p = new P(1);
		i = i + 1;
	}
	var a : i64 = p.x;
	if (a != 1) return 99;
	return nd;
}

fn with_alias () : i64 {
	var i : i64 = 0;
	var p : ptr P = new P(1);
	var q : ptr P = p;
	nd = 0;
	while (i < 3) {
		p = new P(2);
		if (q.x != 1) return 99;
		i = i + 1;
	}
	var a : i64 = p.x;
	if (a != 2) return 99;
	return nd;
}

pub fn main () : i64 {
	if (basic() != 31) return 1;
	if (with_defer() != 31) return 2;
	if (with_init() != 4) return 3;
	if (with_alias() != 3) return 4;
	return 0;
}
