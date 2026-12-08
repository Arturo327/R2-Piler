from "stdlib" import malloc, free;

var g : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { g += self.x; }
}

fn grab (p : ptr C) : i64 { return p.x; }

pub fn main () : i64 {
	var a : ptr C = new C(1);
	drop a;
	var b : ptr C = new C(2);
	reset b(3);
	var d : i64[] = new i64[2];
	d[0] = 4;
	var e : ptr C = new C;
	drop e;
	var f : ptr C = new C(5);
	var r : i64 = grab(f) + d[0] + b.x;
	delete f;
	var s : C = C(6);
	return r + s.x;
}