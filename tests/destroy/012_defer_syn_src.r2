import "stdlib";

fn sink (_p : ptr i64) : void { }

pub fn make (v : i64) : ptr i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	@p = v;
	defer (p) stdlib::free(p);
	return p;
}

pub fn make2 (v : i64) : ptr i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	@p = v;
	defer (p) {
		@p = @p + 1;
		stdlib::free(p);
	}
	return p;
}

pub fn main () : i64 {
	var q : ptr i64 = make(7);
	var w : ptr i64 = make2(7);
	var t : i64 = @q + @w;
	q = NULL;
	w = NULL;
	sink(q);
	sink(w);
	return t - 14;
}
