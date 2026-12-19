class P {
	x : f64;
	y : f32;

	init (self, x : f64, y : f32) { self.x = x; self.y = y; }
}

pub fn main() : i64 {
	var zero : f32 = 0.0;
	var nan : f64 = 0.0 / 0.0;
	var nanf : f32 = zero / zero;
	var a : P = P(nan, zero);
	var b : P = P(0.0, zero);
	var c : P = P(-0.0, zero);
	var d : P = P(0.0, nanf);
	var r : i64 = 0;

	if (a == a) { r += 1; }
	if (a != a) { r += 2; }
	if (b == c) { r += 4; }
	if (b != c) { r += 8; }
	if (d == d) { r += 16; }
	if (d != d) { r += 32; }
	return r;
}
