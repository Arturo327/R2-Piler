var seq : i64 = 0;

class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { seq = seq * 10 + self.x; }
}

pub fn main () : i64 {
	var c : C = C(1);
	defer (c) seq = seq * 10 + 2;
	reset c(3);
	drop c;
	return seq;
}
