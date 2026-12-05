fn cvt(x : u64, y : i8) : f64 { return (x as f64) + (y as f64); }

fn pick(c : i64, a : f32, b : f32) : f32 { return c != 0 ? a : b; }

pub fn main() : i64 {
	var a : any = 1.5;
	var b : f64 = a as f64;
	var n : f32 = -0.0;
	var c : f32 = pick(1, n, 2.5);
	var d : f64 = cvt(18446744073709551615, -1);
	if (b) { return 1; }
	return c as i64 + d as i64;
}
