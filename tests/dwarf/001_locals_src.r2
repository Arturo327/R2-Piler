fn addi (a : i64, b : i64) : i64 {
	return a + b;
}
pub fn main() : i64 {
	var x : i64 = addi(20, 22);
	var y : i64 = x + 1;
	if (y != 43) { return 1; }
	return y;
}
