module "app";

import "lib";

fn sink (_p : ptr i64) : void { }

pub fn main () : i64 {
	var q : ptr i64 = lib::make(7);
	var v : i64 = @q;
	var v2 : i64 = @q;
	q = NULL;
	sink(q);
	var s : i64 = lib::seen_now();
	return s * 10 + v + v2 - 84;
}
