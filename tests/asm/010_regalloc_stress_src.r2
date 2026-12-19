// M3: scratch margin. Fourteen variables are live across `t = v0 + v1`, so
// after coloring every register is occupied by a live home. `t` itself has
// only two uses and stays spilled, so without SCRATCH_MIN the backend has no
// register to materialize the add (`no scratch register available`). The
// regalloc repair pass must spill caller-saved homes until two scratch
// registers are free; the value stays correct because the spilled homes are
// reloaded from their slots.
// f064_squeeze() = 2 * (11 + 12 + ... + 24) + (11 + 12) = 490 + 23 = 513.
var f064_g0 : i64 = 1;
var f064_g1 : i64 = 2;
var f064_g2 : i64 = 3;
var f064_g3 : i64 = 4;
var f064_g4 : i64 = 5;
var f064_g5 : i64 = 6;
var f064_g6 : i64 = 7;
var f064_g7 : i64 = 8;
var f064_g8 : i64 = 9;
var f064_g9 : i64 = 10;
var f064_g10 : i64 = 11;
var f064_g11 : i64 = 12;
var f064_g12 : i64 = 13;
var f064_g13 : i64 = 14;

fn f064_squeeze() : i64 {
	var v0 : i64 = f064_g0 + 10;
	var v1 : i64 = f064_g1 + 10;
	var v2 : i64 = f064_g2 + 10;
	var v3 : i64 = f064_g3 + 10;
	var v4 : i64 = f064_g4 + 10;
	var v5 : i64 = f064_g5 + 10;
	var v6 : i64 = f064_g6 + 10;
	var v7 : i64 = f064_g7 + 10;
	var v8 : i64 = f064_g8 + 10;
	var v9 : i64 = f064_g9 + 10;
	var v10 : i64 = f064_g10 + 10;
	var v11 : i64 = f064_g11 + 10;
	var v12 : i64 = f064_g12 + 10;
	var v13 : i64 = f064_g13 + 10;
	var t : i64 = v0 + v1;
	return v0 + v0 + v1 + v1 + v2 + v2 + v3 + v3 + v4 + v4
		+ v5 + v5 + v6 + v6 + v7 + v7 + v8 + v8 + v9 + v9
		+ v10 + v10 + v11 + v11 + v12 + v12 + v13 + v13 + t;
}

pub fn f064_main() : i64 {
	if (f064_squeeze() == 513) {
		return 0;
	}
	return 1;
}

// M3: fixed registers across DIV/MOD and a variable shift. x/y/z/w stay live
// across the whole loop body, so the repair pass must spill any of them that
// coloring put in %rax/%rdx (DIV/MOD clobbers) or %rcx (variable shift count).
// The loop also keeps the divisor y live across the DIV and MOD, which forces
// the backend to load the divisor into scratch instead of assuming %rdx.
// f065_mix(17, 3, 9): x=28, y=10, z=23, w=19, each iteration adds
// 2 + 3 + (19 << 10) + 28 + 10 + 23 + 19 = 19541, then 9 * 19541 + 80 = 175949.
fn f065_mix(a : i64, b : i64, n : i64) : i64 {
	var x : i64 = a + 11;
	var y : i64 = b + 7;
	var z : i64 = a + b + 3;
	var w : i64 = a - b + 5;
	var s : i64 = 0;
	var i : i64 = 0;
	while (i < n) {
		var q : i64 = x / y;
		var r : i64 = z % y;
		var k : i64 = w << y;
		s = s + q + r + k + x + y + z + w;
		i = i + 1;
	}
	return s + x + y + z + w;
}

pub fn f065_main() : i64 {
	if (f065_mix(17, 3, 9) == 175949) {
		return 0;
	}
	return 1;
}

var f069_g1 : i64 = 1;
var f069_g2 : i64 = 2;
var f069_g3 : i64 = 3;
var f069_g4 : i64 = 4;
var f069_g5 : i64 = 5;
var f069_g6 : i64 = 6;
var f069_g7 : i64 = 7;
var f069_g8 : i64 = 8;
var f069_g9 : i64 = 9;
var f069_g10 : i64 = 10;
var f069_g11 : i64 = 11;
var f069_g12 : i64 = 12;
var f069_g13 : i64 = 13;
var f069_g14 : i64 = 14;
var f069_g15 : i64 = 15;
var f069_g16 : i64 = 16;
var f069_g17 : i64 = 17;
var f069_g18 : i64 = 18;

pub fn f069_main () : i64
{
	var a : i64 = f069_g1;
	var b : i64 = f069_g2;
	var c : i64 = f069_g3;
	var d : i64 = f069_g4;
	var e : i64 = f069_g5;
	var f : i64 = f069_g6;
	var g : i64 = f069_g7;
	var h : i64 = f069_g8;
	var i : i64 = f069_g9;
	var j : i64 = f069_g10;
	var k : i64 = f069_g11;
	var l : i64 = f069_g12;
	var m : i64 = f069_g13;
	var n : i64 = f069_g14;
	var o : i64 = f069_g15;
	var p : i64 = f069_g16;
	var q : i64 = f069_g17;
	var r : i64 = f069_g18;

	var t1 : i64 = a + 5000000000 - 5000000000;
	var t2 : i64 = r * 7;
	var t3 : i64 = r / 10 + r % 10;
	var t4 : i64 = q / c + q % c;
	var t5 : i64 = (p << c) - (p >> c);
	var t6 : i64 = (a < 5000000000) + (r > 4294967296);

	return a + b + c + d + e + f + g + h + i + j + k + l + m + n + o + p + q + r
			+ t1 + t2 + t3 + t4 + t5 + t6;
}

// presion de registros con div/mod/shift variables y una llamada dentro del bucle
fn f072_mix (a : i64, b : i64) : i64 { return (a * 31 + b) & 1048575; }

pub fn f072_main () : i64
{
	var a : i64 = 7;
	var b : i64 = 11;
	var c : i64 = 13;
	var d : i64 = 17;
	var e : i64 = 19;
	var f : i64 = 23;
	var g : i64 = 29;
	var s : i64 = 0;

	for (var i : i64 = 1; i <= 50; i = i + 1) {
		s = s + (a / ((b & 7) + 1)) + (c % ((d & 15) + 1));
		a = (a + (e << (f & 7)) + i) & 65535;
		b = (b ^ (s >> 3)) & 65535;
		c = (c + f072_mix(a, g) + (i % 5)) & 65535;
		d = (d + (s % 11) + (a >> (b & 3))) & 65535;
		e = (e + (d / 3) + i) & 65535;
		f = (f + b + c) & 65535;
		g = (g ^ (e + f)) & 65535;
		s = s & 16777215;
	}
	return ((s ^ (s >> 8) ^ (s >> 16)) + a + (b >> 3) + c + (d >> 5) + e + f + g) & 255;
}

// cadenas de copias, argumentos, retornos y if/else sobre variables (coalescing y hints)
fn f073_add3 (a : i64, b : i64, c : i64) : i64 { return a + b * 2 + c * 3; }

fn f073_pick (c : i64, a : i64, b : i64) : i64
{
	var r : i64;
	if (c) { r = a; } else { r = b; }
	return r;
}

pub fn f073_main () : i64
{
	var x : i64 = 5;
	var y : i64 = x;
	var z : i64 = y;
	var s : i64 = 0;

	for (var i : i64 = 0; i < 20; i = i + 1) {
		var t : i64 = x;
		x = y + i;
		y = z + t;
		z = t ^ x;
		s = s + f073_add3(x & 255, y & 255, z & 255);
		if (s & 1) { t = x; } else { t = y; }
		s = s + t + f073_pick(i & 1, x & 15, y & 15);
	}
	return s & 255;
}

// P1.a: clobbers exactos. `f084_step` es una hoja que solo escribe rax/r11; los
// valores vivos a través de la llamada que están en homes caller-saved no
// argumento no necesitan save/restore. a,b,c,d se usan después de cada
// llamada, así que un clobber mal calculado cambia el resultado.
fn f084_step(x : i64) : i64 {
	return x * 3 + 1;
}

pub fn f084_main() : i64 {
	var a : i64 = 1;
	var b : i64 = 2;
	var c : i64 = 3;
	var d : i64 = 4;
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < 50) {
		s = s + a + b + c + d;
		s = s + f084_step(i);
		a = a + 1;
		b = b + 2;
		c = c + 3;
		d = d + 4;
		i = i + 1;
	}

	if (s != 16475) { return 1; }
	if (a != 51 || b != 102 || c != 153 || d != 204) { return 2; }
	return 0;
}

// P1.a: el resumen de clobbers es transitivo (como gtouch). main llama f085_a
// f085_a -> f085_b -> f085_c; f085_c usa seis locals, así que ensucia registros caller-saved que
// main no puede asumir intactos f085_a través de la llamada. k/m viven en el
// bucle y se comprueban al final.
fn f085_c(x : i64) : i64 {
	var p : i64 = x + 1;
	var q : i64 = x + 2;
	var r : i64 = x + 3;
	var u : i64 = x + 4;
	var v : i64 = x + 5;
	var w : i64 = x + 6;

	return p + q + r + u + v + w;
}

fn f085_b(x : i64) : i64 {
	return f085_c(x) + 1;
}

fn f085_a(x : i64) : i64 {
	return f085_b(x) + 1;
}

pub fn f085_main() : i64 {
	var s : i64 = 0;
	var i : i64 = 0;
	var k : i64 = 7;
	var m : i64 = 9;

	while (i < 40) {
		s = s + f085_a(i) + k + m;
		k = k + 1;
		m = m + 2;
		i = i + 1;
	}

	if (s != 8580) { return 1; }
	if (k != 47 || m != 89) { return 2; }
	return 0;
}

// P1.b: shrink-wrapping de callee-saved. El camino `n <= 0` sale antes de la
// región que usa los registros callee-saved, así que sus saves se mueven
// detrás del guard (con el edge move de `n` como única excepción). Ambos
// caminos se ejecutan y se comprueban.
fn f086_step(x : i64) : i64 {
	return (x * 3 + 1) & 65535;
}

fn f086_work(n : i64) : i64 {
	if (n <= 0) { return 7; }

	var a : i64 = 1;
	var b : i64 = 2;
	var c : i64 = 3;
	var d : i64 = 4;
	var e : i64 = 5;
	var f : i64 = 6;
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < n) {
		s = s + a + b + c + d + e + f + f086_step(i);
		a = (a + b) & 65535;
		b = (b + c) & 65535;
		c = (c + d) & 65535;
		d = (d + e) & 65535;
		e = (e + f) & 65535;
		f = (f + i) & 65535;
		i = i + 1;
	}
	return s & 255;
}

pub fn f086_main() : i64 {
	if (f086_work(0) != 7) { return 1; }
	if (f086_work(5) != 110) { return 2; }
	return 0;
}

pub fn main() : i64 {
	if ((f064_main() & 255) != 0) { return 1; }
	if ((f065_main() & 255) != 0) { return 2; }
	if ((f069_main() & 255) != 185) { return 3; }
	if ((f072_main() & 255) != 140) { return 4; }
	if ((f073_main() & 255) != 64) { return 5; }
	if ((f084_main() & 255) != 0) { return 6; }
	if ((f085_main() & 255) != 0) { return 7; }
	if ((f086_main() & 255) != 0) { return 8; }
	return 0;
}
