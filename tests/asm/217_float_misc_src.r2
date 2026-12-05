struct P { x : f64; y : f32; }

fn psum (p : P) : f64 { return p.x + (p.y as f64); }

var ga : f64 = 1.25;

pub fn main() : i64 {
	var f : f32 = 1.5;
	var d : f64 = f;
	var p : P = { .x = 2.5, .y = 0.5 };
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
	return r + (d as i64) + (psum(p) as i64) + (xs[2] as i64) + (ga as i64);
}
