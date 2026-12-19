fn f143_incrementar(x : &i64, valor : i64) {
	x += valor;
}

pub fn f143_main() : i64 {
	var numero : i64 = 10;
	f143_incrementar(numero, 5);
	if (numero == 15) return 0;
	return 1;
}

struct f144_P {
	x: i64;
	y: i64;
}

fn f144_movep(p : &f144_P, dx : i64) {
	p.x += dx;
}

fn f144_inc(v : &i64) {
	v += 1;
}

fn f144_copy(dst : &f144_P, src : &f144_P) {
	dst = src;
}

pub fn f144_main() : i64 {
	var a : f144_P = {.x = 1, .y = 2};
	f144_movep(a, 4);
	if (a.x != 5) return 1;
	f144_inc(a.x);
	if (a.x != 6) return 2;
	arr v : i64[2] = {10, 20};
	f144_inc(v[0]);
	if (v[0] != 11) return 3;
	var q : ptr i64 = $a.x;
	f144_inc(@q);
	if (a.x != 7) return 4;
	var b : f144_P = {.x = 0, .y = 0};
	f144_copy(b, a);
	if (b.x != 7) return 5;
	if (b.y != 2) return 6;
	return 0;
}

fn f145_bump2(x : &i64) {
	x += 1;
}

fn f145_bump(x : &i64) {
	f145_bump2(x);
}

fn f145_getp(x : &i64) : ptr i64 {
	return $x;
}

fn f145_advance(p : &ptr i64) {
	p = p + 1;
}

pub fn f145_main() : i64 {
	var n : i64 = 10;
	f145_bump(n);
	if (n != 11) return 1;
	if (f145_getp(n) != $n) return 2;
	arr vals : i64[4] = {1, 2, 3, 4};
	var q : ptr i64 = $vals[0];
	f145_advance(q);
	if (q != $vals[1]) return 3;
	if (@q != 2) return 4;
	return 0;
}

extern fn memset(s : &i8, c : i32, n : u64) : ptr void;

pub fn f146_main() : i64 {
	var b : i8 = 0;
	memset(b, 65, 1);
	if (b != 65) return 1;
	return 0;
}

struct f147_P { x : i64; y : i64; }

fn f147_pair() : i64, u32 { return 3, 4; }

fn f147_bump() : i64 {
	static var n = 0;
	n += 1;
	return n;
}

pub fn f147_main() : i64 {
	var a = 33;
	var s = "hola";
	var e = {.x = 5, .y = 6} as f147_P;
	var u = 5u;
	var ch = 'a';
	var x, y = f147_pair();
	static var st = 4;
	var total = a + e.x + e.y + (u as i64) + (ch as i64) + x + y + st;
	var i = 0;
	for (var k = 0; k < 3; k++) { total += k; i += 1; }
	if (s[0] != 'h') return 1;
	if (i != 3) return 2;
	total += f147_bump() + f147_bump();
	return total;
}

struct f148_P { x : i64; y : i64; }
arr f148_g : i64[4] = {10, 20, 30, 40};

fn f148_pick(x : i64[]) : i64[] { return x; }
fn f148_mk(v : i64) : f148_P { return {.x = v, .y = v + 1} as f148_P; }

pub fn f148_main() : i64 {
	var s = f148_pick(f148_g);
	var n = s.len;
	var p = $s[0];
	var v = @p;
	var m = f148_g[2];
	var e = f148_mk(5);
	var t = e.x + e.y;
	return s[1] + n + v + m + t;
}

pub fn main() : i64 {
	if ((f143_main() & 255) != 0) { return 1; }
	if ((f144_main() & 255) != 0) { return 2; }
	if ((f145_main() & 255) != 0) { return 3; }
	if ((f146_main() & 255) != 0) { return 4; }
	if ((f147_main() & 255) != 163) { return 5; }
	if ((f148_main() & 255) != 75) { return 6; }
	return 0;
}
