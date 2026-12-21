var events : i64 = 0;
var flag : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; events = events * 10 + 1; }
}

struct S { c : C; }

fn branch () : i64 {
	var c : C = C(5);
	if (flag != 0) { defer (c) events = events * 10 + 9; }
	var a : i64 = c.x;
	return a * 0 + events;
}

fn loop0 () : i64 {
	var c : C = C(5);
	var i : i64 = 0;
	while (i < 0) {
		defer (c) events = events * 10 + 9;
		i = i + 1;
	}
	var a : i64 = c.x;
	return a * 0 + events;
}

fn loop3 () : i64 {
	var c : C = C(5);
	var i : i64 = 0;
	while (i < 3) {
		defer (c) events = events * 10 + 9;
		i = i + 1;
	}
	var a : i64 = c.x;
	return a * 0 + events;
}

pub fn main () : i64 {
	flag = 0;
	events = 0;
	if (branch() != 1) return 1;
	flag = 1;
	events = 0;
	if (branch() != 91) return 2;
	events = 0;
	if (loop0() != 1) return 3;
	events = 0;
	if (loop3() != 9991) return 4;
	events = 0;
	var s : S = {.c = C(5)};
	defer (s.c) events = events * 10 + 9;
	s.c = C(7);
	var x : i64 = s.c.x;
	if (x != 7) return 5;
	if (events != 911) return 6;
	return 0;
}
