pub fn main () : i64 {
	arr a : i32[3] = {10, 20, 30};
	var v : i32[] = a;
	if (v.len != 3) { return 1; }
	if (v[1] != 20) { return 2; }
	return 0;
}
