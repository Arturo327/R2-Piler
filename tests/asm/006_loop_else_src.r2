pub fn f137_main() : i64 {
	arr m : i64[2][3] = {{1, 2, 3}, {4, 5, 6}};
	var outer : i64 = 0;

	for (var i, j : m) {
		outer += 1;
		outer += i;
		outer += j;
		break;
	}
	return outer - 3;
}

pub fn f138_main() : i64 {
	var i : i64 = 0;
	var a : i64 = 0;
	var b : i64 = 0;
	var c : i64 = 0;

	while (i < 3) {
		i++;
	} else {
		a = 1;
	}

	for (var j : i64 = 0; j < 3; j++) {
		if (j == 1) continue;
	} else {
		b = 1;
	}

	var k : i64 = 0;

	while (k < 5) {
		k++;
		if (k == 2) break;
	} else {
		c = 1;
	}
	return (a == 1 && b == 1 && c == 0) ? 0 : 1;
}

pub fn f139_main() : i64 {
	var inner : i64 = 0;
	var outer : i64 = 0;

	for (var i : i64 = 0; i < 3; i++) {
		for (var j : i64 = 0; j < 3; j++) {
			if (j == 1) continue 2;
		} else {
			inner += 1;
		}
	} else {
		outer = 1;
	}

	var s : i64 = 0;
	var t : i64 = 0;

	for (var a : i64 = 0; a < 3; a++) {
		for (var b : i64 = 0; b < 3; b++) {
			if (a == 1 && b == 1) break 2;
		} else {
			s += 1;
		}
	} else {
		t = 1;
	}

	return (inner == 0 && outer == 1 && s == 1 && t == 0) ? 0 : 1;
}

pub fn f140_main() : i64 {
	var s : i64 = 0;
	var flag : i64 = 0;

	for (var i : i64 = 0; i < 3; i++) {
		while (flag) {
			s += 100;
		} else {
			if (i == 1) break;
			s += 1;
		}
	}
	return s - 1;
}

pub fn f141_main() : i64 {
	arr m : i64[2][2] = {{1, 2}, {3, 4}};
	var e : i64 = 0;

	for (var i, j : m) {
		if (j == 1) break;
	} else {
		e += 1;
	}
	return e - 1;
}

pub fn f142_main() : i64 {
	var s : i64 = 0;

	for (var i : i64 = 0; i < 3; i++) {
		s += i;
	} else {
		s += i;
	}
	return s - 6;
}

var f313_seen : i64 = 0;
fn f313_add (v : i64) : void { f313_seen = f313_seen * 10 + v; }
pub fn f313_main () : i64 {
	var j : i64 = 0;
	while (j < 3) {
		j = j + 1;
		var k : i64 = 0;
		while (k < 10) {
			k = k + 1;
			if (k == 1) { continue 2; }
			if (k == 2) { break 2; }
			f313_add(k);
		}
	}
	return f313_seen;
}

pub fn main() : i64 {
	if ((f137_main() & 255) != 0) { return 1; }
	if ((f138_main() & 255) != 0) { return 2; }
	if ((f139_main() & 255) != 0) { return 3; }
	if ((f140_main() & 255) != 0) { return 4; }
	if ((f141_main() & 255) != 0) { return 5; }
	if ((f142_main() & 255) != 0) { return 6; }
	if ((f313_main() & 255) != 0) { return 7; }
	return 0;
}
