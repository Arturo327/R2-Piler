import C "layout.h";

fn sum (a : i32, b : i32) : i32 { return a + b; }

pub fn main () : i64
{
	var p : layout::Point = {.x = 1, .y = 2};
	var v : layout::Value = {.i = 0};
	var m : layout::Mixed = {};
	var q : layout::Pair = {.a = {.x = 3, .y = 4}, .b = {.x = 5, .y = 6}};
	var f : layout::BinOp = sum;

	if (sizeof(layout::Point) + layout::base() != 8) { return 1; }
	if (sizeof(layout::Mixed) + layout::base() != 12) { return 2; }
	if (offsetof(layout::Mixed, b) + layout::base() != 4) { return 3; }
	if (sizeof(layout::Pair) + layout::base() != 16) { return 4; }
	if (sizeof(layout::HasDouble) + layout::base() != 16) { return 10; }
	if (offsetof(layout::HasDouble, i) + layout::base() != 8) { return 11; }
	if ((layout::Color.BLUE as i32) + layout::base() != -3) { return 5; }
	if (f(p.x, p.y) + layout::base() != 3) { return 6; }
	if (q.b.y + layout::base() != 6) { return 7; }
	v.i = 9;
	if (v.i != 9) { return 8; }
	m.a = 1;
	if (m.a != 1) { return 9; }
	return 0;
}