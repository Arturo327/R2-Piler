import "core";
var saved : ptr i64 = NULL;
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = 77;
	defer (p) saved = p;
	sink(@p);
	var v : i64 = @saved;
	core::free(saved);
	return v - 77;
}
