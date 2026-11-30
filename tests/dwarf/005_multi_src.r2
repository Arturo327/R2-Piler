fn dos () : i64, u32 {
	return 7, 9;
}
pub fn main () : i64 {
	var x : i64, y : u32 = dos();
	if (x != 7 || y != 9) { return 1; }
	return 0;
}
