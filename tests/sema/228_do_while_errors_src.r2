fn missing(c : i64) : i64 {
	do {
		c++;
	} while (c < 3);
}

fn bad_else() : void {
	do {
	} while (1) else {
		break;
	}
}

fn bad_level(c : i64) : void {
	do {
		break 2;
	} while (c);
}

fn body_scope(c : i64) : void {
	do {
		var x : i64 = c;
	} while (x > 0);
}

pub fn main() : i64 {
	var c : i64 = 0;
	bad_else();
	bad_level(c);
	body_scope(c);
	return missing(c);
}
