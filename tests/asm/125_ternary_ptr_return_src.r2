import "core";

var ev : i64 = 0;

class VB {
	x : i64;
	init (self, x : i64) { self.x = x; }
	virtual fn f (self) : i64 { return self.x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + 1; }
}

class VD(VB) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; ev = ev * 10 + 2; }
}

fn vfun (flag : i64) : ptr VB {
	return flag != 0 ? new VD(3, 4) : new VB(5);
}

class NB {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + 1; }
}

class ND(NB) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; ev = ev * 10 + 2; }
}

fn nfun (flag : i64) : ptr NB {
	return flag != 0 ? new ND(3, 4) : new NB(5);
}

pub fn main () : i64 {
	var p : ptr VB = vfun(0);
	if (p.x != 5 || ev != 1) return 1;
	ev = 0;
	var q : ptr VB = vfun(1);
	if (q.x != 3 || ev != 21) return 2;
	ev = 0;
	var r : ptr NB = nfun(0);
	if (r.x != 5 || ev != 1) return 3;
	ev = 0;
	var s : ptr NB = nfun(1);
	if (s.x != 3 || ev != 1) return 4;
	return 0;
}
