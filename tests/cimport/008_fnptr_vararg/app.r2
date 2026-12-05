import C "api.h";

fn dbl (x : i32) : i32 { return x * 2; }

fn plus (a : i32, b : i32) : i32 { return a + b; }

pub fn main () : i64
{
	var g : api::BinOp = plus;

	if (api::apply(dbl, 21) != 42) { return 1; }
	if (api::apply2(g, 20, 22) != 42) { return 2; }
	if (api::sum(3, 1, 2, 3) != 6) { return 3; }
	return 0;
}