var f246_seen : i64 = 0;
fn f246_add (v : i64) : void { f246_seen = f246_seen * 10 + v; }
pub fn f246_main () : i64 {
	var n : i64 = 1;
	defer (n) f246_add(n);
	if (f246_seen != 0) return 90;
	n = 2;
	var s : i64 = f246_seen;
	return s * 10 + n - 12;
}

var f247_seen : i64 = 0;
fn f247_add (v : i64) : void { f247_seen = f247_seen * 10 + v; }
pub fn f247_main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	defer (n) f247_add(n);
	n = 2;
	if (f247_seen != 0) return 90;
	m = 3;
	var s : i64 = f247_seen;
	return s * 100 + m - 103;
}

var f248_seen : i64 = 0;
fn f248_add (v : i64) : void { f248_seen = f248_seen * 10 + v; }
fn f248_sink (_v : i64) : void { }
pub fn f248_main () : i64 {
	var n : i64 = 1;
	defer (n) f248_add(1);
	defer (n) f248_add(2);
	var u : i64 = n;
	f248_sink(u);
	var s : i64 = f248_seen;
	return s - 21;
}

import "core";

fn f250_sink (_p : ptr i64) : void { }

pub fn f250_main () : i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = 7;
	defer (p) core::free(p);
	var v : i64 = @p;
	p = NULL;
	f250_sink(p);
	return v - 7;
}

var f261_seen : i64 = 0;
fn f261_add (v : i64) : void { f261_seen = f261_seen * 10 + v; }
fn f261_sink (_v : i64) : void { }

pub fn f261_main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	defer (n) f261_add(n);
	if (m == 2) { m = 3; }
	f261_sink(m);
	var s : i64 = f261_seen;
	return s - 1;
}

var f262_seen : i64 = 0;
fn f262_add (v : i64) : void { f262_seen = f262_seen * 10 + v; }

pub fn f262_main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	defer (n) f262_add(n);
	if (m == 2) { m = 3; }
	var s : i64 = f262_seen;
	return s - 1;
}

var f263_seen : i64 = 0;
fn f263_add (v : i64) : void { f263_seen = f263_seen * 10 + v; }
fn f263_sink (_v : i64) : void { }

pub fn f263_main () : i64 {
	var n : i64 = 1;
	var m : i64 = n;
	if (n == 1) { f263_sink(n); }
	defer (n) f263_add(n);
	m = 2;
	var s : i64 = f263_seen;
	f263_sink(m);
	return s - 1;
}

from "core" import malloc, free;
var f275_seen : i64 = 0;
fn f275_add (v : i64) : void { f275_seen = f275_seen * 10 + v; }
pub fn f275_main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 3;
	defer (p) f275_add(1);
	defer (p) f275_add(2);
	return f275_seen;
}


var f282_seen : i64 = 0;

fn f282_note (q : ptr i64) : void { if (q[0] == 77) f282_seen += 1; }

struct f282_S {
	p : ptr i64;
}

pub fn f282_main () : i64 {
	var s : f282_S;
	s.p = core::malloc (8);
	if (s.p == NULL) return 9;
	s.p[0] = 77;
	defer (s.p) f282_note (s.p);
	return f282_seen == 1 ? 0 : 9;
}


fn f283_sink (_q : ptr i64) : void { }

fn f283_f (p : borrow ptr i64) : void {
	defer (p) f283_sink (p);
}

pub fn f283_main () : i64 {
	var p : ptr i64 = core::malloc (8);
	f283_f (p);
	return 0;
}


var f289_seen : i64 = 0;
fn f289_note(p : ptr i64) : void { f289_seen = f289_seen * 10 + @p; }

pub fn f289_main() : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 1;
	defer (p) f289_note(p);
	p = malloc(8) as ptr i64;
	@p = 2;
	return f289_seen;
}

pub fn main() : i64 {
	if ((f246_main() & 255) != 0) { return 1; }
	if ((f247_main() & 255) != 0) { return 2; }
	if ((f248_main() & 255) != 0) { return 3; }
	if ((f250_main() & 255) != 0) { return 4; }
	if ((f261_main() & 255) != 0) { return 5; }
	if ((f262_main() & 255) != 0) { return 6; }
	if ((f263_main() & 255) != 0) { return 7; }
	if ((f275_main() & 255) != 21) { return 8; }
	if ((f282_main() & 255) != 0) { return 9; }
	if ((f283_main() & 255) != 0) { return 10; }
	if ((f289_main() & 255) != 1) { return 11; }
	return 0;
}
