import "core";
from "core" import malloc, free;

fn f() : i64 {
	var t : i64 = 0;
	var i : i64 = 0;
	while (i < 3) {
		var p : ptr i64 = new i64;
		@p = i;
		i += 1;
		if (i < 3) { continue; }
		t += @p;
	}
	return t;
}

pub fn main() : i64 { return f(); }
