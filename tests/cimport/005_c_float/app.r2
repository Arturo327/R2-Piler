import C "float.h";

pub fn main () : i64
{
	if (float::ok(1) != 2) { return 1; }
	if (float::scale(2.5) != 5.0) { return 2; }

	var p : float::Pair = { .x = 1.5, .y = 2.25 };
	if (float::pair_sum($p) != 3.75) { return 3; }

	var s : f32 = 2.5;
	if (float::check_f64("x", s) != 1) { return 4; }
	return 0;
}
