import "core";
var hits : i64 = 0;

class D {
	y : i64;
	init (self, y : i64) { self.y = y; }
	destroy (self) { hits = hits * 10 + self.y; }
}

struct S { c : D; }

fn st () : i64 {
	hits = 0;
	var s : S = {.c = D(2)};
	s.c.y = 9;
	var a : i64 = s.c.y;
	if (a != 9) return 1;
	if (hits != 9) return 2;
	return 0;
}

struct S2 { z : i64; c : D; }

fn st_off () : i64 {
	hits = 0;
	var s : S2 = {.z = 0, .c = D(2)};
	s.c.y = 9;
	var a : i64 = s.c.y;
	var b : i64 = s.z;
	if (a != 9 || b != 0) return 1;
	if (hits != 9) return 2;
	return 0;
}

fn arrf () : i64 {
	hits = 0;
	arr a : D[2] = {D(2), D(4)};
	a[0].y = 9;
	var x : i64 = a[0].y;
	var w : i64 = a[1].y;
	if (x != 9 || w != 4) return 1;
	if (hits != 49) return 2;
	return 0;
}

fn sl () : i64 {
	hits = 0;
	var a : D[] = new D[2];
	a[0] = D(2);
	a[1] = D(4);
	a[0].y = 9;
	var x : i64 = a[0].y;
	var w : i64 = a[1].y;
	if (x != 9 || w != 4) return 1;
	if (hits != 94) return 2;
	return 0;
}

pub fn main () : i64 {
	if (st() != 0) return 1;
	if (st_off() != 0) return 2;
	if (arrf() != 0) return 3;
	if (sl() != 0) return 4;
	return 0;
}
