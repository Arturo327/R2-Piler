import "core";
from "core" import malloc, free;

fn f(c : i64) : i64 {
	var p : ptr i64 = NULL;
	var i : i64 = 0;
	while (i < 3) {
		p = new i64;
		@p = i;
		if (c != 0) { return @p; }
		i += 1;
	}
	return 9;
}

pub fn main() : i64 { return f(1) * 10 + f(0); }
