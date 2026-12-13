import "core";
from "core" import malloc, free;

fn make(c : i64) : ptr i64 {
	if (c != 0) { var p : ptr i64 = malloc(8) as ptr i64; @p = 1; return p; }
	var q : ptr i64 = malloc(8) as ptr i64; @q = 2; return q;
}

pub fn main() : i64 {
	var a : ptr i64 = make(0);
	var b : ptr i64 = make(1);
	return @a * 10 + @b;
}
