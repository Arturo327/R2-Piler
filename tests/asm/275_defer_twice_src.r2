from "stdlib" import malloc, free;
var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
pub fn main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 3;
	defer (p) add(1);
	defer (p) add(2);
	return seen;
}
