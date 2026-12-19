var f271_dc : i64 = 0;
class f271_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f271_dc += self.x; }
}
fn f271_sink (_v : i64) : void { }
pub fn f271_main () : i64 {
	var a : f271_C = f271_C(1);
	var b : f271_C = f271_C(2);
	f271_sink(b.x);
	b = a;
	f271_sink(b.x);
	return b.x + f271_dc * 10;
}

var f317_seen : i64 = 0;
fn f317_add (v : i64) : void { f317_seen = f317_seen * 10 + v; }
class f317_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f317_add(self.x); }
}
struct f317_S { f : f317_C; }
fn f317_sink (_v : i64) : void { }
pub fn f317_main () : i64 {
	var c : f317_C = f317_C(5);
	var s : f317_S = {.f = c};
	c = f317_C(7);
	f317_sink(s.f.x);
	f317_sink(c.x);
	return f317_seen;
}

var f343_hits : i64 = 0;
class f343_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f343_hits += self.x; } }
fn f343_sink (_v : i64) : void { }

struct f343_H { c : f343_Caja; }
pub fn f343_main () : i64 { var h : f343_H; h.c = f343_Caja(1); h.c = f343_Caja(2); f343_sink(h.c.x); return f343_hits; }

var f345_hits : i64 = 0;
class f345_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f345_hits += self.x; } }
fn f345_sink (_v : i64) : void { }

pub fn f345_main () : i64 { var a : f345_Caja; var b : f345_Caja; a = b = f345_Caja(5); f345_sink(a.x); f345_sink(b.x); return f345_hits; }

var f346_hits : i64 = 0;
class f346_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f346_hits += self.x; } }
fn f346_sink (_v : i64) : void { }

struct f346_H { c : f346_Caja; }
pub fn f346_main () : i64 { var h : f346_H = {.c = f346_Caja(5)}; var h2 : f346_H = h; h2.c = f346_Caja(7); f346_sink(h2.c.x); f346_sink(h.c.x); return f346_hits; }

var f350_hits : i64 = 0;
class f350_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f350_hits += self.x; } }
fn f350_sink (_v : i64) : void { }

var f350_gv : i64 = 0;
pub fn f350_main () : i64 { var c : f350_Caja = f350_Caja(5); if (f350_gv > 0) { f350_sink(c.x); } else { f350_sink(f350_gv); } f350_sink(f350_gv); return f350_hits; }

var f351_hits : i64 = 0;
class f351_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f351_hits += self.x; } }
fn f351_sink (_v : i64) : void { }

class f351_C2 { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f351_hits += self.x; } op = (self, b : f351_C2) : void { self.x = b.x + 100; } }
pub fn f351_main () : i64 { var b : f351_C2 = f351_C2(2); var a : f351_C2 = b; f351_sink(a.x); return f351_hits; }

var f356_hits : i64 = 0;

class f356_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f356_hits += self.x; }
}

fn f356_make () : f356_Caja {
	var c : f356_Caja = f356_Caja(5);
	defer (c) f356_hits += 100;
	return c;
}

pub fn f356_main () : i64 {
	var q : f356_Caja = f356_make();
	var v : i64 = q.x;
	return f356_hits + v - 5;
}

pub fn main() : i64 {
	if ((f271_main() & 255) != 31) { return 1; }
	if ((f317_main() & 255) != 57) { return 2; }
	if ((f343_main() & 255) != 3) { return 3; }
	if ((f345_main() & 255) != 5) { return 4; }
	if ((f346_main() & 255) != 12) { return 5; }
	if ((f350_main() & 255) != 5) { return 6; }
	if ((f351_main() & 255) != 104) { return 7; }
	if ((f356_main() & 255) != 105) { return 8; }
	return 0;
}
