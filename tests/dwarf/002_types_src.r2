enum Dias : u8 { Lunes = 0, Martes, Miercoles }
fn use_variants () : i64 { return Dias.Lunes as i64 + Dias.Miercoles as i64; }
struct Punto { x : i64; y : i64; }
union Valor { n : i64; b : i64; }
fn valor_b (v : ptr Valor) : i64 { return v.b; }
struct Bits { a : u3; b : i5; }
struct Fn { f : ptr fn() : i32; n : i32; }
fn cuarenta () : i32 { return 40; }

pub fn main() : i64 {
	var d : Dias = Dias.Martes;
	var p : Punto = {.x = 1, .y = 2};
	var v : Valor = {.n = 3};
	var b : Bits = {.a = 1, .b = 2};
	var f : Fn = {.f = cuarenta, .n = 5};
	if (d != Dias.Martes) { return 1; }
	if (p.x != 1 || p.y != 2) { return 2; }
	if (v.n != 3 || valor_b($v) != 3) { return 3; }
	if (b.a != 1) { return 4; }
	if (f.f() != 40 || f.n != 5) { return 5; }
	if (use_variants() != 2) { return 9; }
	return 0;
}
