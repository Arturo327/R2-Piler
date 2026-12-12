import "stdlib";

var seen : i64 = 0;
fn sink (_p : ptr i64) : void { }

fn consume_it (p : ptr i64) : void {
	defer (p) {
		seen = @p;
		stdlib::free(p);
	}
}

pub fn main () : i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	@p = 42;
	consume_it(p);
	p = NULL;
	sink(p);
	return seen - 42;
}
