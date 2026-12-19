fn once(c : i64) : i64 {
	var n : i64 = 0;
	do {
		n++;
	} while (c);
	return n;
}

fn else_test() : i64 {
	var i : i64 = 0;
	var sum : i64 = 0;
	do {
		i++;
		if (i == 2) continue;
		sum = sum + i;
	} while (i < 4) else {
		sum = sum + 10;
	}
	return sum;
}

fn break_test() : i64 {
	var i : i64 = 0;
	var sum : i64 = 0;
	do {
		i++;
		if (i == 3) break;
		sum = sum + i;
	} while (i < 10) else {
		sum = sum + 100;
	}
	return sum;
}

fn nested(c : i64) : i64 {
	var count : i64 = 0;
	var i : i64 = 0;
	do {
		i++;
		var j : i64 = 0;
		do {
			j++;
			if (j == 2) continue 2;
			count++;
		} while (j < 3);
	} while (i < c);
	return count;
}

fn nested_break(c : i64) : i64 {
	var count : i64 = 0;
	var i : i64 = 0;
	do {
		i++;
		var j : i64 = 0;
		do {
			j++;
			if (i == 2 && j == 1) break 2;
			count++;
		} while (j < 3);
	} while (i < c) else {
		count = count + 100;
	}
	return count;
}

fn ret_body(c : i64) : i64 {
	do {
		return 7;
	} while (c);
}

pub fn main() : i64 {
	return once(0) + else_test() + break_test() + nested(3)
			+ nested_break(4) + ret_body(1);
}
