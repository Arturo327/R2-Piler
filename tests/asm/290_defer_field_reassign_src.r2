import "core";
from "core" import malloc, free;

var seen : i64 = 0;
fn note(p : ptr i64) : void { seen = seen * 10 + @p; }

struct S { p : ptr i64; }

pub fn main() : i64 {
	var s : S = {.p = malloc(8) as ptr i64};
	@s.p = 3;
	defer (s.p) note(s.p);
	s.p = malloc(8) as ptr i64;
	@s.p = 4;
	return seen;
}
