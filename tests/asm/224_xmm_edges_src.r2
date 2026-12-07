// Float edge moves: different homes on the two sides of an if.
fn pick (c : i64, a : f64, b : f64) : f64 {
	var r : f64 = 0.0;

	if (c != 0) { r = a; } else { r = b; }
	return r + 0.5;
}

pub fn main () : i64 {
	if (pick(1, 2.0, 100.0) != 2.5) { return 1; }
	if (pick(0, 100.0, 4.0) != 4.5) { return 2; }
	return 0;
}
