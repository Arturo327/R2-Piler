import "core";
from "core" import malloc, free;
fn sink (_v : i64) : void { }
fn make () : ptr own ptr i64, i64 {
	var pp : ptr ptr i64 = malloc(8) as ptr ptr i64;
	@pp = malloc(8) as ptr i64;
	@@pp = 9;
	return pp, 2;
}
pub fn main () : i64 { var pp, n = make(); var v : i64 = @@pp; sink(v + n); return 0; }