import "core";

var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
}

pub fn main () : i64 {
	var c : ptr C = new C(5);
	defer (c) ev = ev * 10 + 9;
	reset c(7);
	var a : i64 = c.x;
	if (a != 7 || ev != 957) return 1;
	ev = 0;
	var d : C = C(5);
	defer (d) ev = ev * 10 + 9;
	reset d(7);
	var b : i64 = d.x;
	if (b != 7 || ev != 957) return 2;
	ev = 0;
	var e : ptr C = new C(5);
	var q : ptr C = e;
	defer (e) ev = ev * 10 + 9;
	reset e(7);
	var k : i64 = e.x;
	if (k != 7 || ev != 95) return 3;
	var m : i64 = q.x;
	if (m != 7) return 4;
	return 0;
}
