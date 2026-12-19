var f251_seen : i64 = 0;
fn f251_add (v : i64) : void { f251_seen = f251_seen * 10 + v; }
fn f251_sink (_v : i64) : void { }

class f251_Persona {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f251_add(self.x); }
}

pub fn f251_main () : i64 {
	var c : f251_Persona = f251_Persona(1);
	defer (c) f251_add(c.x + 10);
	c = f251_Persona(2);
	var s : i64 = f251_seen;
	f251_sink(c.x);
	return s - 111;
}

var f258_seen : i64 = 0;
fn f258_add (v : i64) : void { f258_seen = f258_seen * 10 + v; }
fn f258_sink (_v : i64) : void { }

class f258_Persona {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f258_add(self.x); }
}

pub fn f258_main () : i64 {
	var c : f258_Persona = f258_Persona(1);
	defer (c) f258_add(50 + c.x);
	var c2 : f258_Persona = c;
	c = f258_Persona(2);
	f258_sink(c2.x);
	f258_sink(c.x);
	return f258_seen - 5112;
}

var f265_seen : i64 = 0;
fn f265_add (v : i64) : void { f265_seen = f265_seen * 10 + v; }
fn f265_sink (_v : i64) : void { }

class f265_Persona {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f265_add(self.x); }
}

pub fn f265_main () : i64 {
	var c : f265_Persona = f265_Persona(1);
	defer (c) f265_add(50 + c.x);
	var c2 : f265_Persona = f265_Persona(9);
	f265_sink(c2.x);
	c2 = c;
	c = f265_Persona(2);
	f265_sink(c2.x);
	f265_sink(c.x);
	return f265_seen - 14112;
}

var f299_d : i64 = 0;
class f299_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f299_d += self.x; }
}

pub fn f299_main() : i64 {
	var i : i64 = 0;
	while (i < 3) {
		var c : f299_Caja = f299_Caja(2);
		defer (c) f299_d += 10;
		f299_d += c.x * 0;
		i++;
	}
	return f299_d;
}

var f300_d : i64 = 0;
class f300_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f300_d += self.x; }
}

fn f300_f() : i64 {
	var c : f300_Caja = f300_Caja(5);
	defer f300_d += c.x;
	return c.x;
}
pub fn f300_main() : i64 {
	var v : i64 = f300_f();
	return f300_d + v * 0;
}

var f301_d : i64 = 0;
class f301_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f301_d += self.x; }
}

pub fn f301_main() : i64 {
	var c : f301_Caja = f301_Caja(1);
	defer (c) f301_d += 10;
	defer (c) f301_d += 100;
	var a : i64 = c.x;
	return f301_d + a * 0;
}

var f305_d : i64 = 0;
class f305_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f305_d += self.x; }
}

pub fn f305_main() : i64 {
	var c : f305_Caja = f305_Caja(5);
	if (f305_d == 0) { c = f305_Caja(7); }
	var b : i64 = c.x;
	return f305_d + b * 0;
}

var f306_d : i64 = 0;
class f306_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f306_d += self.x; }
}

pub fn f306_main() : i64 {
	var c : f306_Caja = f306_Caja(5);
	defer (c) f306_d += 10;
	if (f306_d == 0) { c = f306_Caja(7); }
	var b : i64 = c.x;
	return f306_d + b * 0;
}

var f309_d : i64 = 0;
class f309_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f309_d += self.x; }
}

pub fn f309_main() : i64 {
	var i : i64 = 0;
	while (i < 3) {
		var c : f309_Caja = f309_Caja(2);
		defer (c) f309_d += 10;
		f309_d +=
			c.x *
			0;
		i++;
	}
	return f309_d;
}

var f312_seen : i64 = 0;
fn f312_add (v : i64) : void { f312_seen = f312_seen * 10 + v; }
fn f312_sink (_v : i64) : void { }
class f312_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f312_sink(self.x); }
}
pub fn f312_main () : i64 {
	var c : f312_C = f312_C(1);
	defer (c) {
		switch (c.x) {
			case (0) { f312_add(20); }
			case (1) { f312_add(21); }
			case (2) { f312_add(22); }
			case (3) { f312_add(23); }
			case (4) { f312_add(24); }
			case (5) { f312_add(25); }
			default { f312_add(29); }
		}
	}
	c = f312_C(2);
	f312_sink(c.x);
	return f312_seen - 21;
}

import "core";
var f335_hits : i64 = 0;
var f335_gv : i64 = 3;
class f335_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f335_hits += self.x; }
}
fn f335_f (v : i64) : ptr f335_Caja {
	var p : ptr f335_Caja = new f335_Caja(v);
	defer (p) {
		switch (f335_gv) {
			case (0) { f335_hits += 100; }
			case (1) { f335_hits += 101; }
			case (2) { f335_hits += 102; }
			case (3) { f335_hits += 10; }
			case (4) { f335_hits += 104; }
			case (5) { f335_hits += 105; }
			case (6) { f335_hits += 106; }
			case (7) { f335_hits += 107; }
			default { f335_hits += 108; }
		}
	}
	return p;
}
pub fn f335_main () : i64 {
	var p : ptr f335_Caja = f335_f(3);
	var a : i64 = p.x;
	return f335_hits + a * 0;
}

var f337_hits : i64 = 0;
class f337_Caja { x : i64; y : i64; init (self, v : i64) { self.x = v; self.y = v + 1; } destroy (self) { f337_hits += self.x + self.y; } }
fn f337_make () : f337_Caja { var c : f337_Caja = f337_Caja(5); defer (c) f337_hits += 100; return c; }
pub fn f337_main () : i64 { var q : f337_Caja = f337_make(); return f337_hits; }

var f355_seq : i64 = 0;

class f355_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f355_seq = f355_seq * 10 + self.x; }
}

pub fn f355_main () : i64 {
	var c : f355_C = f355_C(1);
	defer (c) f355_seq = f355_seq * 10 + 2;
	reset c(3);
	drop c;
	return f355_seq;
}

var f374_d : i64 = 0;
class f374_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f374_d += self.x; } }
fn f374_p1 (p : ptr f374_Caja) : ptr f374_Caja { defer (p) f374_d = f374_d * 10 + 1; return p; }
fn f374_p2 (p : ptr f374_Caja) : ptr f374_Caja { defer (p) f374_d = f374_d * 10 + 2; return p; }
pub fn f374_main () : i64 {
	var p : ptr f374_Caja = new f374_Caja(5);
	var q : ptr f374_Caja = f374_p2(f374_p1(p));
	delete q;
	return f374_d;
}

pub fn main() : i64 {
	if ((f251_main() & 255) != 0) { return 1; }
	if ((f258_main() & 255) != 0) { return 2; }
	if ((f265_main() & 255) != 0) { return 3; }
	if ((f299_main() & 255) != 36) { return 4; }
	if ((f300_main() & 255) != 10) { return 5; }
	if ((f301_main() & 255) != 111) { return 6; }
	if ((f305_main() & 255) != 12) { return 7; }
	if ((f306_main() & 255) != 22) { return 8; }
	if ((f309_main() & 255) != 36) { return 9; }
	if ((f312_main() & 255) != 0) { return 10; }
	if ((f335_main() & 255) != 13) { return 11; }
	if ((f337_main() & 255) != 111) { return 12; }
	if ((f355_main() & 255) != 213) { return 13; }
	if ((f374_main() & 255) != 26) { return 14; }
	return 0;
}
