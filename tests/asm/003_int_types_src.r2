pub fn f022_main() : i64 {
	var c : char = 'A';
	if ((c as i64) == 65) {
		return 0;
	}
	return 1;
}

pub fn f024_main() : i64 {
	var a : u8 = 1;
	var b : i64 = 100;
	var c : u16 = 2;
	var d : i32 = 3;
	var e : i8 = -4;
	var s : i64 = (a as i64) + b + (c as i64) + (d as i64) + (e as i64);
	if (s == 102) {
		return 0;
	}
	return 1;
}

fn f025_f(a : i8, b : u8, c : i16, d : u16, e : i32, g : u32, h : i64) : i64 {
	return (a as i64) + (b as i64) + (c as i64) + (d as i64) + (e as i64) + (g as i64) + h;
}
pub fn f025_main() : i64 {
	var r : i64 = f025_f(1 as i8, 2 as u8, 3 as i16, 4 as u16, 5 as i32, 6 as u32, 7);
	if (r == 28) {
		return 0;
	}
	return 1;
}

// REGRESION B2: recarga de un operando angosto tras call.
// `t = a` (i8) debe recargarse tras el segundo `f037_get()`: sin invalidar
// `rax_v` en stores angostos/calls, el MOVE reutilizaba basura y daba 3.
var f037_n : i8 = 0;
fn f037_get() : i8 {
	f037_n = f037_n + 1;
	return f037_n;
}
pub fn f037_main() : i64 {
	var a : i8 = f037_get();
	var t : i8 = a;
	var b : i8 = f037_get();
	if (a != 1) {
		return 1;
	}
	if (b != 2) {
		return 2;
	}
	if (t != 1) {
		return 3;
	}
	return 0;
}

// REGRESION B2: recarga de un operando angosto tras LD_GLOBAL.
// `t = x` (i8, param) debe sobrevivir al `LD_GLOBAL f038_g`: sin invalidar,
// el MOVE posterior saltaba su `movsbq` y `f038_f(3)` devolvia basura en vez de 3.
var f038_g : i8 = 5;
fn f038_f(x : i8) : i64 {
	var t : i8 = x;
	var q : i8 = f038_g;
	if (x != 3) {
		return 1;
	}
	if (q != 5) {
		return 2;
	}
	return t;
}
pub fn f038_main() : i64 {
	return f038_f(3);
}

// M1: in-place RMW on callee-saved register homes must keep the canonical
// image for signed narrow types: `addb $1, %bl` + `movsbq %bl, <home>`
// (rmw_sext repair). 120 + 300 wraps through 127 down to -92 in i8.
pub fn f056_main() : i64 {
	var c : i8 = 120;
	for (var i : i64 = 0; i < 300; i = i + 1) {
		c = c + 1;
	}
	if (c == -92) {
		return 0;
	}
	return 1;
}

// OPT: narrow PARAM whose home is a physical register. The loop gives `a`
// enough weight to get a register home at -O1 and above, so the PARAM group
// emits a real register-to-register move and then re-extends the narrow
// image in place. f063_f contains a CALL, so it is never inlined.
// f063_f(-3, 5) = -3 * 5 = -15.
fn f063_id(x : i64) : i64 {
	return x;
}
fn f063_f(a : i8, n : i64) : i64 {
	var s : i64 = 0;
	var i : i64 = 0;
	while (i < n) {
		s = s + (a as i64);
		i = i + 1;
	}
	return f063_id(s);
}
pub fn f063_main() : i64 {
	if (f063_f((0 - 3) as i8, 5) == (0 - 15)) {
		return 0;
	}
	return 1;
}

var f070_n1 : i8 = 1;
var f070_n2 : i8 = 2;
var f070_n3 : i8 = 3;
var f070_n4 : u8 = 4;
var f070_n5 : u8 = 5;
var f070_n6 : u8 = 6;
var f070_n7 : i16 = 7;
var f070_n8 : i16 = 8;
var f070_n9 : i16 = 9;
var f070_n10 : u16 = 10;
var f070_n11 : u16 = 11;
var f070_n12 : u16 = 12;
var f070_n13 : i32 = 13;
var f070_n14 : i32 = 14;
var f070_n15 : i32 = 15;
var f070_n16 : u32 = 16;
var f070_n17 : u32 = 17;
var f070_n18 : u32 = 18;

pub fn f070_main () : i64
{
	var a1 : i8 = f070_n1;
	var a2 : i8 = f070_n2;
	var a3 : i8 = f070_n3;
	var a4 : u8 = f070_n4;
	var a5 : u8 = f070_n5;
	var a6 : u8 = f070_n6;
	var a7 : i16 = f070_n7;
	var a8 : i16 = f070_n8;
	var a9 : i16 = f070_n9;
	var a10 : u16 = f070_n10;
	var a11 : u16 = f070_n11;
	var a12 : u16 = f070_n12;
	var a13 : i32 = f070_n13;
	var a14 : i32 = f070_n14;
	var a15 : i32 = f070_n15;
	var a16 : u32 = f070_n16;
	var a17 : u32 = f070_n17;
	var a18 : u32 = f070_n18;

	var s1 : i8 = a1 + a2 + a3;
	var s2 : u8 = a4 + a5 + a6;
	var s3 : i16 = a7 + a8 + a9;
	var s4 : u16 = a10 + a11 + a12;
	var s5 : i32 = a13 + a14 + a15;
	var s6 : u32 = a16 + a17 + a18;

	var t : i64 = 0;
	t = t + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9;
	t = t + a10 + a11 + a12 + a13 + a14 + a15 + a16 + a17 + a18;
	t = t + s1 + s2 + s3 + s4 + s5 + s6;
	return t;
}

// P3: representación raw de tipos estrechos. Las operaciones de ancho nativo
// (add/sub/and/cmp) no re-extienden la imagen en cada iteración; la extensión
// a 64 bits ocurre solo en el consumidor (los `as i64` de la suma).
pub fn f088_main() : i64 {
	var a : i8 = 1;
	var b : i16 = 300;
	var c : i32 = 70000;
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < 100) {
		a = a + 3;
		b = b - 7;
		c = c + 1000;
		s = s + (a as i64) + (b as i64) + (c as i64);
		i = i + 1;
	}

	if (a != 45) { return 1; }
	if (b != (0 - 400)) { return 2; }
	if (c != 170000) { return 3; }
	if (s != 12045052) { return 4; }
	return 0;
}

// P3: parámetros estrechos (sin `normalize_params`) usados a su ancho y
// ensanchados explícitamente a i64. `a` es i8 con signo (debe sign-extenderse
// al ensanchar) y `b` es u8 (zero-extend).
fn f089_mix(a : i8, b : u8, n : i64) : i64 {
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < n) {
		s = s + (a as i64) + (b as i64);
		a = a + 1;
		b = b + 2;
		i = i + 1;
	}
	return s;
}

pub fn f089_main() : i64 {
	if (f089_mix(0 - 3, 250, 4) != 750) { return 1; }
	if (f089_mix(0 - 128, 0, 1) != (0 - 128)) { return 2; }
	return 0;
}

// P3: consumidores de 64 bits sobre valores estrechos raw: shift con contador
// variable (se materializa el valor extendido), división por constante con
// signo (magia a 64 bits) y shift/ mod sin signo de u16.
pub fn f090_main() : i64 {
	var x : i32 = 0 - 12345;
	var sh : i32 = 3;
	var y : i32 = x >> sh;
	var z : i32 = x / 7;
	var w : u16 = 40000;
	var v : u16 = w >> 2;
	var u : u16 = w % 700;

	if (y != (0 - 1544)) { return 1; }
	if (z != (0 - 1763)) { return 2; }
	if (v != 10000) { return 3; }
	if (u != 100) { return 4; }
	return 0;
}

pub fn main() : i64 {
	if ((f022_main() & 255) != 0) { return 1; }
	if ((f024_main() & 255) != 0) { return 2; }
	if ((f025_main() & 255) != 0) { return 3; }
	if ((f037_main() & 255) != 0) { return 4; }
	if ((f038_main() & 255) != 3) { return 5; }
	if ((f056_main() & 255) != 0) { return 6; }
	if ((f063_main() & 255) != 0) { return 7; }
	if ((f070_main() & 255) != 86) { return 8; }
	if ((f088_main() & 255) != 0) { return 9; }
	if ((f089_main() & 255) != 0) { return 10; }
	if ((f090_main() & 255) != 0) { return 11; }
	return 0;
}
