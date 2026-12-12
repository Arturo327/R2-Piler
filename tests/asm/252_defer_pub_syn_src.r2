import "stdlib";

var seen : i64 = 0;
fn sink (_p : ptr i64) : void { }

pub fn make (v : i64) : ptr i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	@p = v;
	defer (p) {
		seen = seen * 10 + @p;
		stdlib::free(p);
	}
	return p;
}

pub fn main () : i64 {
	var q : ptr i64 = make(7);
	var v : i64 = @q;
	if (seen != 0) return 90;
	var v2 : i64 = @q;
	q = NULL;
	sink(q);
	return seen * 10 + v + v2 - 84;
}
