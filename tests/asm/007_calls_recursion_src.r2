fn f010_add7(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, g : i64) : i64 {
	return a + b + c + d + e + f + g;
}
pub fn f010_main() : i64 {
	var r : i64 = f010_add7(1, 2, 3, 4, 5, 6, 7);
	if (r == 28) {
		return 0;
	}
	return 1;
}

fn f011_fact(n : i64) : i64 {
	if (n <= 1) {
		return 1;
	}
	return n * f011_fact(n - 1);
}
pub fn f011_main() : i64 {
	if (f011_fact(5) == 120) {
		return 0;
	}
	return 1;
}

pub fn main() : i64 {
	if ((f010_main() & 255) != 0) { return 1; }
	if ((f011_main() & 255) != 0) { return 2; }
	return 0;
}
