import "core";
from "core" import malloc, free;

fn fill(pp : ptr own ptr i64, n : borrow ptr u64) : i64 {
	@pp = new i64;
	@@pp = 34;
	@n = 1;
	return 3;
}

pub fn main() : i64 {
	var line : ptr i64 = NULL;
	var n : u64 = 0;
	var r : i64 = fill($line, $n);
	return r * 10 + @line;
}
