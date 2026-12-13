from "stdlib" import malloc, free;
fn id (p : ptr i64) : ptr i64 { return p; }
pub fn main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 1;
	var q : ptr i64 = id(p);
	return @q;
}
