import "core";

extern fn _exit (code : i32) : void;

var hits : i64 = 0;

class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits * 10 + 1; }
}

class D(B) {
	y : i64;
	destroy (self) { self.y = self.y; hits = hits * 10 + 2; }
}

struct S { c : D; }

class GB {
	gx : i64;
	init (self, x : i64) { self.gx = x; }
	destroy (self) { self.gx = self.gx; _exit(11); }
}

class GD(GB) {
	gy : i64;
	destroy (self) { self.gy = self.gy; _exit(22); }
}

var g : GD = GD(5);

pub fn main () : i64 {
	var bad : i64 = 0;
	if (g.gx != 5) { _exit(7); }
	var s : S = {.c = D(5)};
	var sx : i64 = s.c.x;
	var h1 : i64 = hits;
	bad = bad + (sx != 5) + (h1 != 21);
	hits = 0;
	arr a : D[2] = {D(1), D(3)};
	var a0 : i64 = a[0].x;
	var a1 : i64 = a[1].x;
	var h2 : i64 = hits;
	bad = bad + (a0 != 1) + (a1 != 3) + (h2 != 2121);
	hits = 0;
	var sl : D[] = new D[2];
	sl[0] = D(1);
	sl[1] = D(3);
	var sr : i64 = sl[0].x;
	var h3 : i64 = hits;
	bad = bad + (sr != 1) + (h3 != 2121);
	if (bad != 0) { _exit(1); }
	return 0;
}
