var destroys : i64 = 0;
var last : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) {
		destroys += 1;
		last = self.x;
	}
}

pub fn main () : i64 {
	var a : C = C(5);
	var b : C = C(6);
	var x : i64 = a.x;
	var y : i64 = b.x;
	return x + y + destroys * 10 + last;
}