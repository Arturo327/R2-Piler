import "core";

fn sink (_p : ptr i64) : void { }

pub fn main () : i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = 7;
	defer (p) core::free(p);
	var v : i64 = @p;
	p = NULL;
	sink(p);
	return v - 7;
}
