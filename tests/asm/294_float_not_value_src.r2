fn f(x : f64) : i64 { return !x; }

pub fn main() : i64 {
	var a : f64 = 0.0;
	var b : f32 = 2.5;
	var r : i64 = !a * 10 + !b + f(0.0);
	if (!a) { r += 100; }
	return r;
}
