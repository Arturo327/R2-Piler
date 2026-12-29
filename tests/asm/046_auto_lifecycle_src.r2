import "core";
from "core" import malloc, free;


var f230_destroys : i64 = 0;

class f230_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f230_destroys += self.x; }
}

pub fn f230_main () : i64 {
	var p : ptr f230_C = new f230_C(3);
	var q : ptr f230_C = new f230_C(4);
	var r : i64 = p.x + q.x;
	return r + f230_destroys * 10;
}

var f231_destroys : i64 = 0;
var f231_last : i64 = 0;

class f231_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) {
		f231_destroys += 1;
		f231_last = self.x;
	}
}

pub fn f231_main () : i64 {
	var a : f231_C = f231_C(5);
	var b : f231_C = f231_C(6);
	var x : i64 = a.x;
	var y : i64 = b.x;
	return x + y + f231_destroys * 10 + f231_last;
}


var f232_destroys : i64 = 0;

class f232_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f232_destroys += self.x; }
}

pub fn f232_main () : i64 {
	var a : ptr f232_C = new f232_C(1);
	drop a;
	var b : ptr f232_C = new f232_C(2);
	reset b(3);
	var c : ptr f232_C = new f232_C;
	c.x = 0;
	var d : i64[] = new i64[2];
	d[0] = 3;
	var e : i64 = d[0] + b.x;
	return e + f232_destroys * 10;
}


var f233_destroys : i64 = 0;

class f233_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f233_destroys += self.x; }
}

fn f233_make (v : i64) : ptr f233_C {
	return new f233_C(v);
}

pub fn f233_main () : i64 {
	var p : ptr f233_C = f233_make(7);
	var r : i64 = p.x;
	delete p;
	return r + f233_destroys * 10;
}


var f234_k : i64 = 0;

class f234_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f234_k = f234_k * 10 + self.x; }
}

fn f234_branch (c : i64) : i64 {
	var o : ptr f234_C = new f234_C(1);
	var r : i64 = 0;
	if (c > 0) {
		var a : ptr f234_C = new f234_C(2);
		r = a.x;
	} else {
		var b : ptr f234_C = new f234_C(3);
		r = b.x;
	}
	return r + o.x;
}

pub fn f234_main () : i64 {
	var a : i64 = f234_branch(1);
	var b : i64 = f234_branch(0);
	return a + b + f234_k;
}


var f235_k : i64 = 0;

class f235_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f235_k = f235_k * 10 + self.x; }
}

fn f235_run (n : i64) : i64 {
	var s : i64 = 0;
	var o : ptr f235_C = new f235_C(1);
	for (var i : i64 = 0; i < n; i = i + 1) {
		var q : ptr f235_C = new f235_C(2);
		s = s + q.x;
		if (i == 1) { continue; }
		if (i == 3) { break; }
	}
	return s + o.x;
}

pub fn f235_main () : i64 {
	return f235_run(5) + f235_k;
}

var f269_dc : i64 = 0;
class f269_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f269_dc += 10; }
}
pub fn f269_main () : i64 {
	var p : ptr f269_C = new f269_C;
	delete p;
	var q : ptr f269_C = new f269_C(1);
	delete q;
	return f269_dc;
}

var f270_dc : i64 = 0;
class f270_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f270_dc += 1; }
}
fn f270_maybe (c : i64, p : ptr f270_C) : void {
	var _q : ptr f270_C = p;
	if (c != 0) { delete _q; }
}
pub fn f270_main () : i64 {
	var _a : ptr f270_C = new f270_C(1);
	var _b : ptr f270_C = new f270_C(2);
	f270_maybe(0, _a);
	f270_maybe(1, _b);
	return f270_dc;
}

var f272_dc : i64 = 0;
class f272_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f272_dc += 1; }
}
fn f272_pick (v : i64) : i64 { return v; }
fn f272_sink (_v : i64) : void { }
pub fn f272_main () : i64 {
	var p : ptr f272_C = NULL;
	if (f272_pick(1) != 0) { p = new f272_C(1); }
	f272_sink(p != NULL ? p.x : 0);
	var q : ptr f272_C = f272_pick(0) != 0 ? new f272_C(2) : NULL;
	f272_sink(q != NULL ? q.x : 0);
	var s : ptr f272_C = f272_pick(1) != 0 ? new f272_C(3) : NULL;
	f272_sink(s != NULL ? s.x : 0);
	return f272_dc;
}

var f273_dc : i64 = 0;
class f273_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f273_dc += self.x; }
}
fn f273_pick (v : i64) : i64 { return v; }
fn f273_sink (_v : i64) : void { }
fn f273_f (c : i64) : i64 {
	var p : ptr f273_C = new f273_C(1);
	f273_sink(p.x);
	if (f273_pick(c) != 0) { return 1; }
	return 2;
}
pub fn f273_main () : i64 {
	f273_f(1);
	f273_f(0);
	return f273_dc;
}

var f274_dc : i64 = 0;
class f274_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f274_dc += 1; }
}
struct f274_SPC { p : ptr i64; c : f274_C; }
struct f274_SCP { c : f274_C; p : ptr i64; }
fn f274_sink (_v : i64) : void { }
pub fn f274_main () : i64 {
	var s1 : f274_SPC = {.p = malloc(8) as ptr i64, .c = f274_C(1)};
	@s1.p = 7;
	var s2 : f274_SCP = {.c = f274_C(2), .p = malloc(8) as ptr i64};
	@s2.p = 8;
	arr _a : (ptr i64)[2] = {NULL, NULL};
	_a[0] = malloc(8) as ptr i64;
	_a[0] = malloc(8) as ptr i64;
	arr _d : (ptr i64)[3] = {NULL, NULL, NULL};
	var i : i64 = 0;
	while (i < 3) { _d[i] = malloc(8) as ptr i64; i += 1; }
	var r : i64 = @s1.p + @s2.p;
	f274_sink(r);
	return f274_dc * 10 + r;
}

pub fn main() : i64 {
	if ((f230_main() & 255) != 77) { return 1; }
	if ((f231_main() & 255) != 37) { return 2; }
	if ((f232_main() & 255) != 66) { return 3; }
	if ((f233_main() & 255) != 77) { return 4; }
	if ((f234_main() & 255) != 90) { return 5; }
	if ((f235_main() & 255) != 214) { return 6; }
	if ((f269_main() & 255) != 10) { return 7; }
	if ((f270_main() & 255) != 1) { return 8; }
	if ((f272_main() & 255) != 2) { return 9; }
	if ((f273_main() & 255) != 2) { return 10; }
	if ((f274_main() & 255) != 35) { return 11; }
	return 0;
}
