pub fn main() : i64 {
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
