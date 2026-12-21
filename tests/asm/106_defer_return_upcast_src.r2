import "core";

var deferred : i64 = 0;
var hits : i64 = 0;

class B {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; hits = hits + 1; }
}

class D(B) {
	y : i64;
	init (self, x : i64, y : i64) { super(x); self.y = y; }
	destroy (self) { self.y = self.y; hits = hits + 1; }
}

fn make () : ptr B {
	var p : ptr D = new D(3, 4);
	defer (p) deferred = deferred + 1;
	return p;
}

pub fn main () : i64 {
	var q : ptr B = make();
	var r : i64 = q.x;
	if (r != 3) return 1;
	if (deferred != 1) return 2;
	if (hits != 2) return 3;
	return 0;
}
