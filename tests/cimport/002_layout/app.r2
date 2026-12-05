import C "layout.h";

fn sum (a : i32, b : i32) : i32 { return a + b; }

pub fn main () : i64
{
	var p : Point = {.x = 1, .y = 2};
	var v : Value = {.i = 0};
	var m : Mixed = {};
	var q : Pair = {.a = {.x = 3, .y = 4}, .b = {.x = 5, .y = 6}};
	var f : BinOp = sum;

	if (sizeof(Point) + base() != 8) { return 1; }
	if (sizeof(Mixed) + base() != 12) { return 2; }
	if (offsetof(Mixed, b) + base() != 4) { return 3; }
	if (sizeof(Pair) + base() != 16) { return 4; }
	if (sizeof(HasDouble) + base() != 16) { return 10; }
	if (offsetof(HasDouble, i) + base() != 8) { return 11; }
	if ((Color.BLUE as i32) + base() != -3) { return 5; }
	if (f(p.x, p.y) + base() != 3) { return 6; }
	if (q.b.y + base() != 6) { return 7; }
	v.i = 9;
	if (v.i != 9) { return 8; }
	m.a = 1;
	if (m.a != 1) { return 9; }
	return 0;
}