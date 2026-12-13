from "stdlib" import malloc, free;
struct SPN { p : ptr i64; n : i64; }
pub fn main () : i64 {
	var s : SPN = {.p = malloc(8) as ptr i64, .n = 3};
	@s.p = 7;
	return @s.p + s.n;
}
