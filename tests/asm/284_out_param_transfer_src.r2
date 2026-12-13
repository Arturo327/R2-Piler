import "core";
from "core" import malloc, free;

fn set(q : &ptr i64) : void { q = malloc(8) as ptr i64; @q = 42; }
fn setpp(pp : ptr ptr i64) : void { @pp = new i64; @@pp = 7; }

pub fn main() : i64 {
	var p : ptr i64 = NULL;
	set(p);
	var a : i64 = @p;
	var q : ptr i64 = NULL;
	setpp($q);
	return a + @q;
}
