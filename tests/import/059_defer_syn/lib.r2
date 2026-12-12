module "lib";

import "stdlib";

var seen : i64 = 0;

pub fn make (v : i64) : ptr i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	@p = v;
	defer (p) {
		seen = seen * 10 + @p;
		stdlib::free(p);
	}
	return p;
}

pub fn seen_now () : i64 {
	return seen;
}
