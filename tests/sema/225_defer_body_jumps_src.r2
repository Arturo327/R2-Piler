pub fn main () : i64 {
	var i : i64 = 0;
	while (i < 1) {
		defer { break; }
		i = i + 1;
	}
	defer {
		var k : i64 = 0;
		while (k < 2) {
			if (k == 1) { break 2; }
			k = k + 1;
		}
	}
	return 0;
}
