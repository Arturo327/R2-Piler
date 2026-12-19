var f012_g : i64 = 42;
pub fn f012_main() : i64 {
	if (f012_g == 42) {
		return 0;
	}
	return 1;
}

var f013_g : i64;
pub fn f013_main() : i64 {
	f013_g = 0;
	if (f013_g == 0) {
		return 0;
	}
	return 1;
}

var f014_x : i64 = f014_y;
var f014_y : i64 = 73;
pub fn f014_main() : i64 {
	if (f014_x == 73) {
		return 0;
	}
	return 1;
}

fn f015_get() : i64 {
	return 42;
}
var f015_a : i64 = f015_get();
var f015_b : i64 = 1;
pub fn f015_main() : i64 {
	if (f015_a == 42) {
		if (f015_b == 1) {
			return 0;
		}
		return 2;
	}
	return 1;
}

var f027_init : i64 = 7;
pub fn f027_main() : i64 {
	if (f027_init == 7) {
		return 0;
	}
	return 1;
}

fn f028_get() : i64 {
	return 1;
}
var f028_g : i64 = f028_get();
fn f028_init() : i64 {
	return 9;
}
pub fn f028_main() : i64 {
	if (f028_g == 1) {
		if (f028_init() == 9) {
			return 0;
		}
		return 2;
	}
	return 1;
}

fn f029_get() : i64 {
	return 7;
}
var f029_init : i64 = f029_get();
pub fn f029_main() : i64 {
	if (f029_init == 7) {
		return 0;
	}
	return 1;
}

pub fn main() : i64 {
	if ((f012_main() & 255) != 0) { return 1; }
	if ((f013_main() & 255) != 0) { return 2; }
	if ((f014_main() & 255) != 0) { return 3; }
	if ((f015_main() & 255) != 0) { return 4; }
	if ((f027_main() & 255) != 0) { return 5; }
	if ((f028_main() & 255) != 0) { return 6; }
	if ((f029_main() & 255) != 0) { return 7; }
	return 0;
}
