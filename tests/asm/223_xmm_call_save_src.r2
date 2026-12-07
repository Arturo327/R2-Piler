// A float stays live across a non-leaf call: save[]/restore must include xmm.
extern fn printf (fmt : ptr i8, ...) : i32;

fn side (x : i64) : i64 { return x + 1; }

pub fn main () : i64 {
	var keep : f64 = 7.5;

	if (printf("x") != 1) { return 1; }
	if (keep != 7.5) { return 2; }
	return keep as i64 + side(1);
}
