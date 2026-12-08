from "stdlib" import malloc, free;

var destroys : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { destroys += self.x; }
}

pub fn main () : i64 {
	var a : ptr C = new C(1);
	drop a;
	var b : ptr C = new C(2);
	reset b(3);
	var c : ptr C = new C;
	c.x = 0;
	var d : i64[] = new i64[2];
	d[0] = 3;
	var e : i64 = d[0] + b.x;
	return e + destroys * 10;
}