module "app";

from "life" import C, make, peek, count;

pub fn main () : i64 {
	var a : C = make(3);
	var b : C = make(4);
	var r : i64 = peek(a) + peek(b);
	return r + count() * 10;
}
