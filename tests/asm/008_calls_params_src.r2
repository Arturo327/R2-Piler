// M2 caller-saved homes: `i`, `acc` and `n` are live across the `f057_step` call
// and keep callee-saved homes; the `i + 1` argument temp and the call result
// are not live across any call, so they take caller-saved homes (%r10/%r11)
// and cost no prologue save (old compiler: 5 callee saves, now 4).
// sum of 3 * (i + 1) + 1 for i = 0..19 is 650.
fn f057_step(x : i64) : i64 {
	return x * 3 + 1;
}
fn f057_chain(n : i64) : i64 {
	var i : i64 = 0;
	var acc : i64 = 0;
	while (i < n) {
		acc = acc + f057_step(i + 1);
		i = i + 1;
	}
	return acc;
}
pub fn f057_main() : i64 {
	if (f057_chain(20) != 650) {
		return 1;
	}
	return 0;
}

// M2 caller-saved homes: `a` is used after the `f058_g` call and keeps a
// callee-saved home; the call result is only live after its call, so it gets
// a caller-saved home (%r10). O0/O1 spill the temps; O2 has no frame save
// left for the callee home in `f058_f`.
// f058_f(4): a = 8, f058_g(8) = 17, 8 + 3 * 17 + 17 = 76.
fn f058_g(x : i64) : i64 {
	return x + 9;
}
fn f058_f(x : i64) : i64 {
	var a : i64 = x * 2;
	var c : i64 = f058_g(a);
	return a + c * 3 + c;
}
pub fn f058_main() : i64 {
	if (f058_f(4) != 76) {
		return 1;
	}
	return 0;
}

// OPT: PARAM/ARG swap. f059_f(a, b) calls f059_g(b, a); f059_f and f059_g both contain a CALL,
// so the inliner leaves them intact at -O2/-O3 and the ARG group really has
// to permute two argument registers.
// f059_f(1, 2) -> f059_g(2, 1) -> f059_h(3, 1) = 3 * 3 + 1 = 10.
fn f059_h(a : i64, b : i64) : i64 {
	return a * 3 + b;
}
fn f059_g(a : i64, b : i64) : i64 {
	return f059_h(a + b, a - b);
}
fn f059_f(a : i64, b : i64) : i64 {
	return f059_g(b, a);
}
pub fn f059_main() : i64 {
	if (f059_f(1, 2) == 10) {
		return 0;
	}
	return 1;
}

// OPT: three-way PARAM/ARG rotation. f060_rot(a, b, c) calls f060_pick(b, c, a); f060_pick
// contains a CALL, so neither f060_rot nor f060_pick is inlined at -O2/-O3.
// f060_rot(1, 2, 3) -> f060_pick(2, 3, 1) = (2 * 7) * 100 + 3 * 10 + 1 = 1431.
fn f060_mix(x : i64) : i64 {
	return x * 7;
}
fn f060_pick(a : i64, b : i64, c : i64) : i64 {
	return f060_mix(a) * 100 + b * 10 + c;
}
fn f060_rot(a : i64, b : i64, c : i64) : i64 {
	return f060_pick(b, c, a);
}
pub fn f060_main() : i64 {
	if (f060_rot(1, 2, 3) == 1431) {
		return 0;
	}
	return 1;
}

// OPT: unused PARAMs mixed with used ones. f061_keep() ignores a and c; both must
// be skipped by the PARAM group (no move, no stack load) while b and d still
// arrive correctly. f061_keep contains a CALL, so it stays out of the inliner.
// f061_call_keep(1, 2, 3, 4) -> f061_keep(4, 3, 2, 1) = f061_id(3) + 1 = 4.
fn f061_id(x : i64) : i64 {
	return x;
}
fn f061_keep(a : i64, b : i64, c : i64, d : i64) : i64 {
	return f061_id(b) + d;
}
fn f061_call_keep(a : i64, b : i64, c : i64, d : i64) : i64 {
	return f061_keep(d, c, b, a);
}
pub fn f061_main() : i64 {
	if (f061_call_keep(1, 2, 3, 4) == 4) {
		return 0;
	}
	return 1;
}

// OPT: 7-argument call whose sources are rotated across the register/stack
// boundary: f062_g(v7, v1, v2, v3, v4, v5, v6). The stack store for ARG 6 must be
// emitted before the register permutation, and scratch loads for spilled
// sources must not clobber a pending argument. f062_spread/f062_g contain CALLs, so
// they are not inlined at -O2/-O3.
// f062_spread(1..7) -> f062_g(7, 1, 2, 3, 4, 5, 6) = (7 + 1) + 2 + 3 + 4 + 5 + 6 = 28.
fn f062_add(a : i64, b : i64) : i64 {
	return a + b;
}
fn f062_g(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, h : i64) : i64 {
	return f062_add(a, b) + c + d + e + f + h;
}
fn f062_spread(v1 : i64, v2 : i64, v3 : i64, v4 : i64, v5 : i64, v6 : i64, v7 : i64) : i64 {
	return f062_g(v7, v1, v2, v3, v4, v5, v6);
}
pub fn f062_main() : i64 {
	if (f062_spread(1, 2, 3, 4, 5, 6, 7) == 28) {
		return 0;
	}
	return 1;
}

// M3: 16 parameters, so targets 6..15 arrive on the stack. Every parameter is
// used twice, which gives all of them a home score: the colorer homes 14 and
// spills two, so the stack PARAM group needs a scratch for the spilled ones
// while the first sixteen PARAM dsts are live. main's ARG group has ten stack
// arguments and must keep its sources intact across the parallel move. f066_wide
// exceeds the inliner budget (INLINE_MAX_INSTRS), so the groups are emitted.
// f066_wide(1..16) = 2 * (1 + ... + 16) = 272.
fn f066_wide(p0 : i64, p1 : i64, p2 : i64, p3 : i64, p4 : i64, p5 : i64,
		p6 : i64, p7 : i64, p8 : i64, p9 : i64, p10 : i64, p11 : i64,
		p12 : i64, p13 : i64, p14 : i64, p15 : i64) : i64 {
	return p0 + p0 + p1 + p1 + p2 + p2 + p3 + p3 + p4 + p4
		+ p5 + p5 + p6 + p6 + p7 + p7 + p8 + p8 + p9 + p9
		+ p10 + p10 + p11 + p11 + p12 + p12 + p13 + p13
		+ p14 + p14 + p15 + p15;
}

pub fn f066_main() : i64 {
	if (f066_wide(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16) == 272) {
		return 0;
	}
	return 1;
}

fn f067_id (x : i64) : i64
{
	return x;
}

fn f067_sum10 (a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, g : i64, h : i64, i : i64, j : i64) : i64
{
	return a + b + c + d + e + f + g + h + i + j;
}

pub fn f067_main () : i64
{
	var a : i64 = f067_id(1);
	var b : i64 = f067_id(2);
	var c : i64 = f067_id(3);
	var d : i64 = f067_id(4);
	var e : i64 = f067_id(5);
	var f : i64 = f067_id(6);
	var g : i64 = f067_id(7);
	var h : i64 = f067_id(8);
	var i : i64 = f067_id(9);
	var j : i64 = f067_id(10);

	return f067_sum10(a, b, c, d, e, f, g, h, i, j);
}

fn f068_id (x : i64) : i64
{
	return x;
}

pub fn f068_main () : i64
{
	var a : i64 = f068_id(1);
	var b : i64 = f068_id(2);
	var c : i64 = f068_id(3);
	var d : i64 = f068_id(4);
	var e : i64 = f068_id(5);
	var f : i64 = f068_id(6);
	var g : i64 = f068_id(7);
	var h : i64 = f068_id(8);
	var i : i64 = f068_id(9);
	var j : i64 = f068_id(10);
	var k : i64 = f068_id(11);
	var l : i64 = f068_id(12);
	var m : i64 = f068_id(13);
	var n : i64 = f068_id(14);
	var o : i64 = f068_id(15);
	var p : i64 = f068_id(16);
	var q : i64 = f068_id(17);
	var r : i64 = f068_id(18);
	var s : i64 = f068_id(19);
	var t : i64 = f068_id(20);

	return a + b + c + d + e + f + g + h + i + j + k + l + m + n + o + p + q + r + s + t;
}

// P5: función no hoja (llamada no-tail => frame > 0) con 7 parámetros, el
// último en pila. Sin %rbp: slots y argumento entrante se direccionan desde
// %rsp (frame + 8). f094_add2 impide que el frame se quede en red zone.
fn f094_add2(a : i64, b : i64) : i64 {
	return a + b;
}

fn f094_fwd7(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, g : i64) : i64 {
	var s : i64 = f094_add2(a, b);

	return s + c + d + e + f + g;
}

pub fn f094_main() : i64 {
	if (f094_fwd7(1, 2, 3, 4, 5, 6, 7) != 28) { return 1; }
	return 0;
}

pub fn main() : i64 {
	if ((f057_main() & 255) != 0) { return 1; }
	if ((f058_main() & 255) != 0) { return 2; }
	if ((f059_main() & 255) != 0) { return 3; }
	if ((f060_main() & 255) != 0) { return 4; }
	if ((f061_main() & 255) != 0) { return 5; }
	if ((f062_main() & 255) != 0) { return 6; }
	if ((f066_main() & 255) != 0) { return 7; }
	if ((f067_main() & 255) != 55) { return 8; }
	if ((f068_main() & 255) != 210) { return 9; }
	if ((f094_main() & 255) != 0) { return 10; }
	return 0;
}
