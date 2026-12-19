// Float register efficiency: -O0 spills every float to its slot, -O1+ keeps
// the eight live accumulators in xmm registers (same optimizer off at both).
pub fn main () : i64 {
	var a : f64 = 0.0;
	var b : f64 = 1.0;
	var c : f64 = 2.0;
	var d : f64 = 3.0;
	var e : f64 = 4.0;
	var f : f64 = 5.0;
	var g : f64 = 6.0;
	var h : f64 = 7.0;
	var i : i64 = 0;

	while (i < 500) {
		a = a + 1.0;
		b = b + 1.0;
		c = c + 1.0;
		d = d + 1.0;
		e = e + 1.0;
		f = f + 1.0;
		g = g + 1.0;
		h = h + 1.0;
		i = i + 1;
	}
	return (a as i64 - 500) + (b as i64 - 500) + (c as i64 - 500)
		+ (d as i64 - 500) + (e as i64 - 500) + (f as i64 - 500)
		+ (g as i64 - 500) + (h as i64 - 500);
}
