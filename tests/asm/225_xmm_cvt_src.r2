// f32 <-> f64 <-> i64 <-> u64 through the real xmm register file.
pub fn main () : i64 {
	var f : f32 = 3.5;
	var d : f64 = f;
	var i : i64 = d as i64;
	var u : u64 = i as u64;
	var f2 : f64 = u as f64;
	var f3 : f32 = f2 as f32;
	var u2 : u64 = f3 as u64;

	if (d != 3.5) { return 1; }
	if (i != 3) { return 2; }
	if (u != 3) { return 3; }
	if (f2 != 3.0) { return 4; }
	if (f3 != 3.0) { return 5; }
	if (u2 != 3) { return 6; }
	return 0;
}
