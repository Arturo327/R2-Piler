// More than 14 floats alive across a loop: the coloring must spill some.
pub fn main () : i64 {
	var a0 : f64 = 1.0;
	var a1 : f64 = 2.0;
	var a2 : f64 = 3.0;
	var a3 : f64 = 4.0;
	var a4 : f64 = 5.0;
	var a5 : f64 = 6.0;
	var a6 : f64 = 7.0;
	var a7 : f64 = 8.0;
	var a8 : f64 = 9.0;
	var a9 : f64 = 10.0;
	var a10 : f64 = 11.0;
	var a11 : f64 = 12.0;
	var a12 : f64 = 13.0;
	var a13 : f64 = 14.0;
	var a14 : f64 = 15.0;
	var a15 : f64 = 16.0;
	var i : i64 = 0;

	while (i < 3) {
		a0 = a0 + 1.0;
		a1 = a1 + 1.0;
		a2 = a2 + 1.0;
		a3 = a3 + 1.0;
		a4 = a4 + 1.0;
		a5 = a5 + 1.0;
		a6 = a6 + 1.0;
		a7 = a7 + 1.0;
		a8 = a8 + 1.0;
		a9 = a9 + 1.0;
		a10 = a10 + 1.0;
		a11 = a11 + 1.0;
		a12 = a12 + 1.0;
		a13 = a13 + 1.0;
		a14 = a14 + 1.0;
		a15 = a15 + 1.0;
		i = i + 1;
	}
	return a0 as i64 + a1 as i64 + a2 as i64 + a3 as i64
		+ a4 as i64 + a5 as i64 + a6 as i64 + a7 as i64
		+ a8 as i64 + a9 as i64 + a10 as i64 + a11 as i64
		+ a12 as i64 + a13 as i64 + a14 as i64 + a15 as i64;
}
