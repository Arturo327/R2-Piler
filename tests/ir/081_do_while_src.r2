fn loop(c : i64) : i64 {
	var i : i64 = 0;
	do {
		i++;
		if (i == 2) continue;
		if (i == 5) break;
	} while (i < c) else {
		i = i + 10;
	}
	return i;
}

pub fn main() : i64 {
	return loop(3);
}
