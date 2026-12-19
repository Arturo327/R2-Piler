fn body_only(c : i64) : i64 {
	var x : i64;
	do {
		x = 1;
	} while (c < 3);
	return x;
}

pub fn main() : i64 {
	return body_only(1);
}
