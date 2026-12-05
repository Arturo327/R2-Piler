fn add(a : f64, b : f64) : f64 { return a + b; }

fn keep(x : f64, y : f32) : f64 {
	var c : f64 = x - x;
	var d : f64 = x * 1.0;
	var e : f64 = x / 1.0;
	var g : f64 = x * 2.0;
	var h : f64 = x + 0.0;
	return c + d + e + g + h + (y as f64);
}

pub fn main() : i64 {
	var k : f64 = add(1.5, 2.25);
	var n : f64 = keep(k, 0.1);
	return (k + n) as i64;
}
