pub fn main() : i64 {
	var x : f64 = 1.0;
	var y : f64 = 2.0;
	var m : f64 = x % y;
	var b : i64 = x & 3;
	var s : i64 = x << 2;
	var r : i64 = ~x;
	return m as i64 + b + s + r;
}
