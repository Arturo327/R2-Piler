import "core";

var count : i64 = 0;

fn bump () { count += 1; }

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { self.x = self.x; }
}

fn f (p : ptr C) : ptr C {
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	defer (p) bump();
	if (p.x < 0) { return p; }
	return p;
}

pub fn main () : i64 {
	var q : ptr C = new C(5);
	var r : ptr C = f(q);
	delete r;
	return count == 65 ? 0 : 1;
}
