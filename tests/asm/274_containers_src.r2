from "stdlib" import malloc, free;
var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { dc += 1; }
}
struct SPC { p : ptr i64; c : C; }
struct SCP { c : C; p : ptr i64; }
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var s1 : SPC = {.p = malloc(8) as ptr i64, .c = C(1)};
	@s1.p = 7;
	var s2 : SCP = {.c = C(2), .p = malloc(8) as ptr i64};
	@s2.p = 8;
	arr _a : (ptr i64)[2] = {NULL, NULL};
	_a[0] = malloc(8) as ptr i64;
	_a[0] = malloc(8) as ptr i64;
	arr _d : (ptr i64)[3] = {NULL, NULL, NULL};
	var i : i64 = 0;
	while (i < 3) { _d[i] = malloc(8) as ptr i64; i += 1; }
	var r : i64 = @s1.p + @s2.p;
	sink(r);
	return dc * 10 + r;
}
