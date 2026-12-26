import "core";

var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
}

fn fval () : C {
	var c : C = C(5);
	defer drop c;
	return c;
}

fn fptr () : ptr C {
	var p : ptr C = new C(5);
	defer delete p;
	return p;
}

fn fother () : C {
	var c : C = C(5);
	var d : C = C(7);
	defer drop d;
	return c;
}

pub fn main () : i64 {
	var d : C = fval();
	if (ev != 0) return 1;
	var a : i64 = d.x;
	if (a != 5 || ev != 5) return 2;
	ev = 0;
	var q : ptr C = fptr();
	if (ev != 0) return 3;
	var b : i64 = q.x;
	if (b != 5 || ev != 5) return 4;
	ev = 0;
	var e : C = fother();
	if (ev != 7) return 5;
	var c : i64 = e.x;
	if (c != 5 || ev != 75) return 6;
	return 0;
}
