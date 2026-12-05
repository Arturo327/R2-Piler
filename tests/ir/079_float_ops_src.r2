var g : f64 = 1.5;

fn f(x : f32, y : f64) : f64 {
	var a : f64 = x + y;
	var b : f64 = a * 2.0;
	var c : f64 = b / y;
	var d : f64 = -c;
	var e : f64 = g;
	var h : i64 = b as i64;
	var k : f32 = d as f32;
	if (a > 1.0 && k != 0.0) { h = h + 1; }
	return a - d + e + (h as f64);
}

pub fn main() : i64 { return f(1.5, 2.0) as i64; }
