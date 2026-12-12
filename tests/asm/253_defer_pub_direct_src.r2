import "stdlib";

fn sink (_p : ptr i64) : void { }

pub fn make (v : i64) : ptr i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	@p = v;
	defer (p) stdlib::free(p);
	return p;
}

pub fn main () : i64 {
	var q : ptr i64 = make(7);
	var v : i64 = @q;
	q = NULL;
	sink(q);
	return v - 7;
}
