from "stdlib" import malloc, free;
var g : ptr i64;
fn stash (p : ptr i64) : void { g = p; }
pub fn main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 2;
	stash(p);
	return @g;
}
