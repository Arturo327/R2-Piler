fn body_returns(c : i64) : i64 {
	do {
		return 1;
	} while (c);
}

fn else_returns(c : i64) : i64 {
	do {
		c++;
	} while (c < 3) else {
		return 2;
	}
}

fn infinite() : i64 {
	do {
	} while (1);
}

fn natural(c : i64) : i64 {
	var x : i64;
	var i : i64 = 0;
	do {
		i++;
	} while (i < c) else {
		x = 5;
	}
	return x;
}

pub fn main() : i64 {
	var c : i64 = 0;
	if (c == 5) return infinite();
	return body_returns(0) + else_returns(0) + natural(0);
}
