import "core";
from "core" import malloc, free;

var seen : i64 = 0;
fn note(p : ptr i64) : void { seen = seen * 10 + @p; }

pub fn main() : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 1;
	defer (p) note(p);
	p = malloc(8) as ptr i64;
	@p = 2;
	return seen;
}
