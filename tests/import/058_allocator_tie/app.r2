module "app";

import "liba";
import "libb";

pub fn main () : i64 {
	var p : ptr i64 = new i64;
	@p = 42;
	return @p - 42;
}
