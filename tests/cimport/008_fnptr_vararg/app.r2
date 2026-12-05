import C "api.h";

fn dbl (x : i32) : i32 { return x * 2; }

fn plus (a : i32, b : i32) : i32 { return a + b; }

pub fn main () : i64
{
	var g : BinOp = plus;

	if (apply(dbl, 21) != 42) { return 1; }
	if (apply2(g, 20, 22) != 42) { return 2; }
	if (sum(3, 1, 2, 3) != 6) { return 3; }
	return 0;
}