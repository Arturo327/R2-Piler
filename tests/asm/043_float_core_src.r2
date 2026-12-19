from "core" import malloc, free;

pub fn f214_main() : i64 {
	var a : f64 = 1.5;
	var b : f64 = 2.25;
	var c : f64 = a + b;
	var d : f64 = c * 2.0;
	var e : f64 = d / 4.0;
	var f : f32 = 0.25;
	var g : i64 = e as i64;
	var h : i64 = (f * 100.0) as i64;
	var n : f64 = -e;
	var z : i64 = (n + 2.0) as i64;
	return 100 + g + h + z;
}

pub fn f215_main() : i64 {
	var nan : f64 = 0.0 / 0.0;
	var z : f64 = 0.0;
	var nz : f64 = -0.0;
	var r : i64 = 0;
	if (nan == nan) { r = r + 1; }
	if (nan != nan) { r = r + 2; }
	if (nan < 1.0) { r = r + 4; }
	if (nan >= 1.0) { r = r + 8; }
	if (z == nz) { r = r + 16; }
	if (nz < z) { r = r + 32; }
	if (nz <= z) { r = r + 64; }
	if (z >= nz) { r = r + 128; }
	return r;
}

struct f217_P { x : f64; y : f32; }

fn f217_psum (p : f217_P) : f64 { return p.x + (p.y as f64); }

var f217_ga : f64 = 1.25;

pub fn f217_main() : i64 {
	var f : f32 = 1.5;
	var d : f64 = f;
	var p : f217_P = { .x = 2.5, .y = 0.5 };
	var a : any = f;
	var b : any = d;
	arr xs : f64[3] = { 1.0, 2.0, 3.0 };
	var r : i64 = 0;
	if (a as f32 == 1.5) { r = r + 1; }
	if (b as f64 == 1.5) { r = r + 2; }
	if (f > 0.0 && f < 2.0) { r = r + 4; }
	if (!f) { r = r + 8; }
	if ((a.value & 0xffffffff) == 0x3fc00000) { r = r + 16; }
	if (b.value == 4609434218613702656) { r = r + 32; }
	return r + (d as i64) + (f217_psum(p) as i64) + (xs[2] as i64) + (f217_ga as i64);
}


fn f218_sum (rest : ...f64) : f64 {
	var s : f64 = 0.0;
	for (var i : rest) { s = s + rest[i]; }
	return s;
}

fn f218_total (rest : ...any) : f64 {
	var s : f64 = 0.0;
	for (var i : rest) { s = s + (rest[i] as f64); }
	return s;
}

pub fn f218_main() : i64 {
	var a : f64 = f218_sum(1.5, 2.5, 3.0);
	var b : f64 = f218_total(1.0, 2.0, 3.0);
	var p : ptr f32 = new f32[4];
	@(p + 2) = 4.5;
	var c : f32 = @(p + 2);
	delete p;
	return (a as i64) * 10 + (b as i64) + (c as i64);
}

pub fn f219_pick (x : f32) : i64 { return 1 + (x as i64); }
pub fn f219_pick (x : u64) : i64 { return 2 + (x as i64); }
pub fn f219_pick (x : f64) : i64 { return 3 + (x as i64); }

pub fn f219_other (x : f64) : i64 { return 10 + (x as i64); }
pub fn f219_other (x : i32) : i64 { return 20 + x; }

pub fn f219_main() : i64 {
	return f219_pick(1.5) + f219_other(1);
}

class f220_C {
	x : f64;
	y : f32;

	init (self, x : f64, y : f32) { self.x = x; self.y = y; }

	fn get (self) : f64 { return self.x + (self.y as f64); }
}

var f220_gc : f220_C = f220_C(1.5, 0.5);

fn f220_readc (p : ptr const f32) : f32 { return @p; }

pub fn f220_main() : i64 {
	var c : f220_C = f220_C(2.5, 0.5);
	var v : f32 = 3.5;
	var r : f32 = f220_readc($v);
	return (c.get() as i64) + (f220_gc.get() as i64) + (r as i64);
}

fn f294_f(x : f64) : i64 { return !x; }

pub fn f294_main() : i64 {
	var a : f64 = 0.0;
	var b : f32 = 2.5;
	var r : i64 = !a * 10 + !b + f294_f(0.0);
	if (!a) { r += 100; }
	return r;
}

class f382_P {
	x : f64;
	y : f32;

	init (self, x : f64, y : f32) { self.x = x; self.y = y; }
}

pub fn f382_main() : i64 {
	var zero : f32 = 0.0;
	var nan : f64 = 0.0 / 0.0;
	var nanf : f32 = zero / zero;
	var a : f382_P = f382_P(nan, zero);
	var b : f382_P = f382_P(0.0, zero);
	var c : f382_P = f382_P(-0.0, zero);
	var d : f382_P = f382_P(0.0, nanf);
	var r : i64 = 0;

	if (a == a) { r += 1; }
	if (a != a) { r += 2; }
	if (b == c) { r += 4; }
	if (b != c) { r += 8; }
	if (d == d) { r += 16; }
	if (d != d) { r += 32; }
	return r;
}

pub fn main() : i64 {
	if ((f214_main() & 255) != 126) { return 1; }
	if ((f215_main() & 255) != 210) { return 2; }
	if ((f217_main() & 255) != 63) { return 3; }
	if ((f218_main() & 255) != 80) { return 4; }
	if ((f219_main() & 255) != 25) { return 5; }
	if ((f220_main() & 255) != 8) { return 6; }
	if ((f294_main() & 255) != 111) { return 7; }
	if ((f382_main() & 255) != 38) { return 8; }
	return 0;
}
