var g : i64 = 7;
pub fn main () : i64 {
	var x : i64 = g;
	var y : i64 = 42;
	if (x + x + y + y != 98) { return 1; }
	return 0;
}
