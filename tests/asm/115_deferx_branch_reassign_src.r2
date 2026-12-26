import "core";
var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
}

fn ptr_if (flag : i64) : i64 {
	var p : ptr C = new C(5);
	defer (p) ev = ev * 10 + 9;
	if (flag != 0) { p = new C(7); }
	var a : i64 = p.x;
	return a;
}

fn val_if (flag : i64) : i64 {
	var c : C = C(5);
	defer (c) ev = ev * 10 + 9;
	if (flag != 0) { c = C(7); }
	var a : i64 = c.x;
	return a;
}

fn val_else (flag : i64) : i64 {
	var c : C = C(5);
	defer (c) ev = ev * 10 + 9;
	if (flag != 0) { c = C(7); } else { c = C(3); }
	var a : i64 = c.x;
	return a;
}

fn ptr_switch (flag : i64) : i64 {
	var p : ptr C = new C(5);
	defer (p) ev = ev * 10 + 9;
	switch (flag) {
	case (0) { }
	default { p = new C(7); }
	}
	var a : i64 = p.x;
	return a;
}

fn ptr_loop (flag : i64) : i64 {
	var p : ptr C = new C(5);
	defer (p) ev = ev * 10 + 9;
	var i : i64 = 0;
	while (i < 1) { if (flag != 0) { p = new C(7); } i = i + 1; }
	var a : i64 = p.x;
	return a;
}

fn ptr_plain (flag : i64) : i64 {
	var p : ptr C = new C(5);
	if (flag != 0) { p = new C(7); }
	var a : i64 = p.x;
	return a;
}

pub fn main () : i64 {
	if (ptr_if(0) != 5 || ev != 95) return 1;
	ev = 0;
	if (ptr_if(1) != 7 || ev != 957) return 2;
	ev = 0;
	if (val_if(0) != 5 || ev != 95) return 3;
	ev = 0;
	if (val_if(1) != 7 || ev != 957) return 4;
	ev = 0;
	if (val_else(0) != 3 || ev != 953) return 5;
	ev = 0;
	if (val_else(1) != 7 || ev != 957) return 6;
	ev = 0;
	if (ptr_switch(0) != 5 || ev != 95) return 7;
	ev = 0;
	if (ptr_switch(1) != 7 || ev != 957) return 8;
	ev = 0;
	if (ptr_loop(0) != 5 || ev != 95) return 9;
	ev = 0;
	if (ptr_loop(1) != 7 || ev != 957) return 10;
	ev = 0;
	if (ptr_plain(0) != 5 || ev != 5) return 11;
	ev = 0;
	if (ptr_plain(1) != 7 || ev != 57) return 12;
	return 0;
}
