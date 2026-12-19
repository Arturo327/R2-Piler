import "core";
from "core" import malloc, free;

var f183_destroys : i64 = 0;
var f183_last : i64 = 0;

class f183_C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) {
		f183_destroys += 1;
		f183_last = self.x;
	}
}

pub fn f183_main() : i64 {
	var c : f183_C = f183_C(5);
	drop c;
	reset c(7);
	drop c;
	return f183_destroys * 10 + f183_last;
}


var f184_count : i64 = 0;

class f184_C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f184_count += self.x; }
}

pub fn f184_main() : i64 {
	var p : ptr f184_C = new f184_C(2);
	delete p;
	var q : ptr f184_C = new(malloc(sizeof(f184_C))) f184_C(3);
	delete(free) q;
	var r : ptr f184_C = new f184_C(4);
	drop r;
	return f184_count;
}


class f185_C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { }
	fn renew(self) { reset self(9); }
}

struct f185_S { c : f185_C; }

fn f185_make() : ptr f185_C { return new f185_C(1); }

pub fn f185_main() : i64 {
	var c : f185_C = f185_C(1);
	arr a : f185_C[2] = {f185_C(2), f185_C(3)};
	var s : f185_S = {.c = f185_C(4)};
	var p : ptr f185_C = new f185_C(5);

	reset a[1](6);
	reset s.c(7);
	reset @p(8);
	c.renew();

	drop a[0];
	drop s.c;
	drop @p;
	drop f185_make();
	var px : i64 = p.x;
	delete p;
	return a[1].x * 1000 + s.c.x * 100 + px * 10 + c.x;
}

pub fn main() : i64 {
	if ((f183_main() & 255) != 37) { return 1; }
	if ((f184_main() & 255) != 9) { return 2; }
	if ((f185_main() & 255) != 133) { return 3; }
	return 0;
}
