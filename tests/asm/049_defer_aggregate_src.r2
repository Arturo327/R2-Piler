var f255_seen : i64 = 0;
fn f255_add (v : i64) : void { f255_seen = f255_seen * 10 + v; }
fn f255_sink (_v : i64) : void { }

pub fn f255_main () : i64 {
	arr a : i32[3] = {1, 2, 3};
	arr b : i32[2] = {4, 5};
	var v : i32[] = a;
	defer (v) f255_add((v.len + v[0]) as i64);
	v = b;
	var s : i64 = f255_seen;
	f255_sink(v[0]);
	return s - 4;
}

var f256_seen : i64 = 0;
fn f256_add (v : i64) : void { f256_seen = f256_seen * 10 + v; }
fn f256_sink (_v : i64) : void { }

struct f256_P {
	x : i64;
	y : i64;
}

pub fn f256_main () : i64 {
	var p : f256_P = {.x = 1, .y = 2};
	defer (p) f256_add(p.x * 10 + p.y);
	p = ({.x = 3, .y = 4} as f256_P);
	var s : i64 = f256_seen;
	f256_sink(p.x);
	return s - 12;
}

var f257_seen : i64 = 0;
fn f257_add (v : i64) : void { f257_seen = f257_seen * 10 + v; }
fn f257_sink (_v : i64) : void { }

struct f257_P {
	x : i64;
	y : i64;
}

pub fn f257_main () : i64 {
	var p : f257_P = {.x = 1, .y = 2};
	defer (p) f257_add(p.x * 10 + p.y);
	p.x = 5;
	f257_sink(p.x);
	var s : i64 = f257_seen;
	return s - 52;
}

var f264_seen : i64 = 0;
fn f264_add (v : i64) : void { f264_seen = f264_seen * 10 + v; }
fn f264_sink (_v : i64) : void { }

struct f264_P {
	x : i64;
	y : i64;
}

fn f264_make_p (v : i64) : f264_P {
	return ({.x = v, .y = v + 1} as f264_P);
}

pub fn f264_main () : i64 {
	var p : f264_P = {.x = 1, .y = 2};
	defer (p) f264_add(p.x * 10 + p.y);
	p = f264_make_p(5);
	var s : i64 = f264_seen;
	f264_sink(p.x);
	return s * 10 + p.x + p.y - 131;
}

import "core";
from "core" import malloc, free;

var f290_seen : i64 = 0;
fn f290_note(p : ptr i64) : void { f290_seen = f290_seen * 10 + @p; }

struct f290_S { p : ptr i64; }

pub fn f290_main() : i64 {
	var s : f290_S = {.p = malloc(8) as ptr i64};
	@s.p = 3;
	defer (s.p) f290_note(s.p);
	s.p = malloc(8) as ptr i64;
	@s.p = 4;
	return f290_seen;
}

var f307_d : i64 = 0;
class f307_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f307_d += self.x; }
}

pub fn f307_main() : i64 {
	var c : f307_Caja = f307_Caja(5);
	defer (c) { var t : i64 = c.x; f307_d += t; }
	var a : i64 = c.x;
	return f307_d + a;
}

var f308_d : i64 = 0;
class f308_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f308_d += self.x; }
}

pub fn f308_main() : i64 {
	var s : f308_Caja[] = new f308_Caja[2];
	s[0] = f308_Caja(3);
	s[1] = f308_Caja(4);
	defer (s[0]) f308_d += s[0].x;
	var a : i64 = s[0].x + s[1].x;
	return f308_d + a * 0;
}

pub fn main() : i64 {
	if ((f255_main() & 255) != 0) { return 1; }
	if ((f256_main() & 255) != 0) { return 2; }
	if ((f257_main() & 255) != 0) { return 3; }
	if ((f264_main() & 255) != 0) { return 4; }
	if ((f290_main() & 255) != 3) { return 5; }
	if ((f307_main() & 255) != 15) { return 6; }
	if ((f308_main() & 255) != 10) { return 7; }
	return 0;
}
