pub fn f002_main() : i64 {
	return 42;
}

pub fn f003_main() : i64 {
	var a : i64 = 100;
	var b : i64 = 7;
	var c : i64 = a + b * 2 - a / b;
	if (c == 100) {
		return 0;
	}
	return 1;
}

pub fn f004_main() : i64 {
	var a : u8 = 200;
	var b : u8 = 100;
	var c : u8 = (a + b) as u8;
	if ((c as i64) == 44) {
		return 0;
	}
	return 1;
}

pub fn f005_main() : i64 {
	var a : i16 = -1000;
	var b : i16 = 7;
	var c : i16 = (a / b) as i16;
	var d : i16 = (a % b) as i16;
	if (c == -142) {
		if (d == -6) {
			return 0;
		}
		return 2;
	}
	return 1;
}

pub fn f006_main() : i64 {
	var a : u64 = 18446744073709551615;
	var b : u64 = 2;
	var c : u64 = (a / b) as u64;
	if (c == 9223372036854775807) {
		return 0;
	}
	return 1;
}

pub fn f007_main() : i64 {
	var a : u8 = 1;
	var n : i64 = 9;
	var b : u8 = (a << n) as u8;
	if ((b as i64) != 0) {
		return 1;
	}
	var c : i8 = -128;
	var d : i8 = (c >> n) as i8;
	if (d != -1) {
		return 2;
	}
	var e : u8 = 255;
	var f : u8 = (e >> n) as u8;
	if ((f as i64) != 0) {
		return 3;
	}
	return 0;
}

pub fn f008_main() : i64 {
	var a : i8 = -5;
	var b : i8 = 3;
	if (a < b) {
		if (b > a) {
			if (a != b) {
				if (a == a) {
					return 0;
				}
			}
		}
	}
	return 1;
}

pub fn f009_main() : i64 {
	var a : u64 = 18446744073709551615;
	var b : u64 = 0;
	if (a > b) {
		if (b < a) {
			if (a >= a) {
				if (b <= b) {
					return 0;
				}
			}
		}
	}
	return 1;
}

pub fn f021_main() : i64 {
	var a : i64 = 300;
	var b : u8 = (a as u8) as u8;
	if ((b as i64) != 44) {
		return 1;
	}
	var c : i8 = -5;
	var d : i64 = c as i64;
	if (d != -5) {
		return 2;
	}
	var e : u8 = 255;
	var f : i64 = e as i64;
	if (f != 255) {
		return 3;
	}
	return 0;
}

pub fn f026_main() : i64 {
	var a : i8 = 5;
	var b : i8 = -a;
	if (b != -5) {
		return 1;
	}
	var c : u8 = 240;
	var d : u8 = (~c) as u8;
	if ((d as i64) != 15) {
		return 2;
	}
	var e : i64 = 0;
	if ((!e) != 1) {
		return 3;
	}
	return 0;
}

var f207_big : i64 = 5000000000;
var f207_neg : i64 = -7;
var f207_ubig : u64 = 5000000000;
var f207_udiv : u64 = 3;

pub fn f207_main() : i64 {
	var q : i64 = f207_big / f207_neg;
	var r : i64 = f207_big % f207_neg;
	if (q != -714285714 || r != 2) { return 1; }

	var a : i64 = 1000;
	var b : i64 = 7;
	if (a / b != 142 || a % b != 6) { return 2; }

	var e : i64 = -1000;
	if (e / b != -142 || e % b != -6) { return 3; }

	var uq : u64 = f207_ubig / f207_udiv;
	var ur : u64 = f207_ubig % f207_udiv;
	if (uq != 1666666666 || ur != 2) { return 4; }
	return 0;
}

pub fn main() : i64 {
	if (f002_main() != 42) { return 1; }
	if (f003_main() != 0) { return 2; }
	if (f004_main() != 0) { return 3; }
	if (f005_main() != 0) { return 4; }
	if (f006_main() != 0) { return 5; }
	if (f007_main() != 0) { return 6; }
	if (f008_main() != 0) { return 7; }
	if (f009_main() != 0) { return 8; }
	if (f021_main() != 0) { return 9; }
	if (f026_main() != 0) { return 10; }
	if (f207_main() != 0) { return 11; }
	return 0;
}
