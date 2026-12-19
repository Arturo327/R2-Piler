pub fn f016_main() : i64 {
	var s : i64 = 0;
	var i : i64 = 1;
	while (i <= 10) {
		s = s + i;
		i = i + 1;
	}
	if (s == 55) {
		return 0;
	}
	return 1;
}

pub fn f017_main() : i64 {
	var s : i64 = 0;
	for (var i : i64 = 0; i < 10; i = i + 1) {
		s = s + i;
	}
	if (s == 45) {
		return 0;
	}
	return 1;
}

pub fn f018_main() : i64 {
	var x : i64 = 5;
	if (x > 10) {
		return 1;
	} elif (x > 3) {
		return 0;
	} else {
		return 2;
	}
}

pub fn f019_main() : i64 {
	var a : i64 = 1;
	var b : i64 = 0;
	var c : i64 = (a && b) as i64;
	if (c != 0) {
		return 1;
	}
	var d : i64 = (a || b) as i64;
	if (d != 1) {
		return 2;
	}
	if ((!b) != 1) {
		return 3;
	}
	return 0;
}

var f020_cnt : i64 = 0;
fn f020_inc(v : i64) : i64 {
	f020_cnt = f020_cnt + 1;
	return v;
}
pub fn f020_main() : i64 {
	var a : i64 = (f020_inc(0) && f020_inc(1)) as i64;
	if (f020_cnt != 1) {
		return 1;
	}
	if (a != 0) {
		return 2;
	}
	var b : i64 = (f020_inc(1) || f020_inc(0)) as i64;
	if (f020_cnt != 2) {
		return 3;
	}
	if (b != 1) {
		return 4;
	}
	return 0;
}

var f107_g : i64 = 0;

fn f107_bump(x : i64) : i64 {
	f107_g = f107_g + 1;
	return x;
}

fn f107_pick(c : i64, a : i64, b : i64) : i64 {
	return c ? a : b;
}

pub fn f107_main() : i64 {
	var t : i64 = 1;
	var f : i64 = 0;
	var a : i64 = 10;
	var b : i64 = 20;
	var c : i64 = a > b ? a : b;

	if (c != 20) { return 1; }
	if ((t ? f107_bump(5) : f107_bump(7)) != 5) { return 2; }
	if (f107_g != 1) { return 3; }
	if ((f ? f107_bump(5) : f107_bump(7)) != 7) { return 4; }
	if (f107_g != 2) { return 5; }

	var p : ptr i64 = $a;
	var q : ptr i64 = t ? p : $b;

	if (@q != 10) { return 6; }

	var x : i8 = a > b ? 1 : 2;
	if (x != 2) { return 7; }

	var n : i64 = a < b ? (b > 15 ? 30 : 40) : 50;
	if (n != 30) { return 8; }

	return f107_pick(t, 3, 4) + f107_pick(f, 3, 4) - 7;
}

pub fn f133_main() : i64 {
	var i : i64 = 0;
	var sum : i64 = 0;

	while (i < 10) {
		i++;
		if (i == 3) continue;
		if (i == 7) break;
		sum += i;
	}
	return sum - 18;
}

pub fn f134_main() : i64 {
	var sum : i64 = 0;

	for (var i : i64 = 0; i < 10; i++) {
		if (i == 5) continue;
		if (i == 8) break;
		sum += i;
	}
	return sum - 23;
}

pub fn f135_main() : i64 {
	var total : i64 = 0;

	for (var i : i64 = 0; i < 4; i++) {
		for (var j : i64 = 0; j < 4; j++) {
			if (i == 2 && j == 2) break 2;
			total += 1;
		}
	}
	return total - 10;
}

pub fn f136_main() : i64 {
	var total : i64 = 0;

	for (var i : i64 = 0; i < 4; i++) {
		for (var j : i64 = 0; j < 4; j++) {
			if (j == 2) continue;
			if (j == 3) continue 2;
			total += 10;
		}
		total += 1000;
	}
	return total - 80;
}

pub fn main() : i64 {
	if ((f016_main() & 255) != 0) { return 1; }
	if ((f017_main() & 255) != 0) { return 2; }
	if ((f018_main() & 255) != 0) { return 3; }
	if ((f019_main() & 255) != 0) { return 4; }
	if ((f020_main() & 255) != 0) { return 5; }
	if ((f107_main() & 255) != 0) { return 6; }
	if ((f133_main() & 255) != 0) { return 7; }
	if ((f134_main() & 255) != 0) { return 8; }
	if ((f135_main() & 255) != 0) { return 9; }
	if ((f136_main() & 255) != 0) { return 10; }
	return 0;
}
