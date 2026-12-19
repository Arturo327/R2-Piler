fn f216_mixed (a : i64, x : f64, b : i64, y : f64, c : i64, z : f64, d : i64, w : f64, e : i64, v : f64, g : i64, u : f64, h : i64, t : f64, i : i64, s : f64, j : i64, r : f64, k : i64, q : f64) : f64 {
	return (a + b + c + d + e + g + h + i + j + k) as f64 + x + y + z + w + v + u + t + s + r + q;
}

fn f216_f32sum (a : f32, b : f32, c : f32, d : f32, e : f32, f : f32, g : f32, h : f32, i : f32, j : f32) : f32 {
	return a + b + c + d + e + f + g + h + i + j;
}

pub fn f216_main() : i64 {
	var v : f64 = f216_mixed(1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5, 8, 8.5, 9, 9.5, 10, 10.5);
	var w : f32 = f216_f32sum(1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0);
	return v as i64 + w as i64;
}

// Real xmm homes: self tail call, tail call to another fn and 10 float args.
fn f221_sum (n : i64, acc : f64) : f64
{
	if (n == 0) { return acc; }
	return f221_sum(n - 1, acc + 1.5);
}

fn f221_dbl (x : f64) : f64 { return x * 2.0; }
fn f221_wrap (x : f64) : f64 { return f221_dbl(x + 1.0); }

fn f221_many (a : f64, b : f64, c : f64, d : f64, e : f64, f : f64,
         g : f64, h : f64, i : f64, j : f64) : f64
{
	return a + b + c + d + e + f + g + h + i + j;
}

pub fn f221_main () : i64 {
	var a : f64 = f221_sum(3, 1.5);
	var b : f64 = f221_wrap(2.0);
	var c : f64 = f221_many(1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0);

	if (a != 6.0) { return 1; }
	if (b != 6.0) { return 2; }
	if (c != 55.0) { return 3; }
	return 0;
}

// More than 14 floats alive across a loop: the coloring must spill some.
pub fn f222_main () : i64 {
	var a0 : f64 = 1.0;
	var a1 : f64 = 2.0;
	var a2 : f64 = 3.0;
	var a3 : f64 = 4.0;
	var a4 : f64 = 5.0;
	var a5 : f64 = 6.0;
	var a6 : f64 = 7.0;
	var a7 : f64 = 8.0;
	var a8 : f64 = 9.0;
	var a9 : f64 = 10.0;
	var a10 : f64 = 11.0;
	var a11 : f64 = 12.0;
	var a12 : f64 = 13.0;
	var a13 : f64 = 14.0;
	var a14 : f64 = 15.0;
	var a15 : f64 = 16.0;
	var i : i64 = 0;

	while (i < 3) {
		a0 = a0 + 1.0;
		a1 = a1 + 1.0;
		a2 = a2 + 1.0;
		a3 = a3 + 1.0;
		a4 = a4 + 1.0;
		a5 = a5 + 1.0;
		a6 = a6 + 1.0;
		a7 = a7 + 1.0;
		a8 = a8 + 1.0;
		a9 = a9 + 1.0;
		a10 = a10 + 1.0;
		a11 = a11 + 1.0;
		a12 = a12 + 1.0;
		a13 = a13 + 1.0;
		a14 = a14 + 1.0;
		a15 = a15 + 1.0;
		i = i + 1;
	}
	return a0 as i64 + a1 as i64 + a2 as i64 + a3 as i64
		+ a4 as i64 + a5 as i64 + a6 as i64 + a7 as i64
		+ a8 as i64 + a9 as i64 + a10 as i64 + a11 as i64
		+ a12 as i64 + a13 as i64 + a14 as i64 + a15 as i64;
}

// A float stays live across a non-leaf call: save[]/restore must include xmm.
extern fn printf (fmt : ptr i8, ...) : i32;

fn f223_side (x : i64) : i64 { return x + 1; }

pub fn f223_main () : i64 {
	var keep : f64 = 7.5;

	if (printf("x") != 1) { return 1; }
	if (keep != 7.5) { return 2; }
	return keep as i64 + f223_side(1);
}

// Float edge moves: different homes on the two sides of an if.
fn f224_pick (c : i64, a : f64, b : f64) : f64 {
	var r : f64 = 0.0;

	if (c != 0) { r = a; } else { r = b; }
	return r + 0.5;
}

pub fn f224_main () : i64 {
	if (f224_pick(1, 2.0, 100.0) != 2.5) { return 1; }
	if (f224_pick(0, 100.0, 4.0) != 4.5) { return 2; }
	return 0;
}

// f32 <-> f64 <-> i64 <-> u64 through the real xmm register file.
pub fn f225_main () : i64 {
	var f : f32 = 3.5;
	var d : f64 = f;
	var i : i64 = d as i64;
	var u : u64 = i as u64;
	var f2 : f64 = u as f64;
	var f3 : f32 = f2 as f32;
	var u2 : u64 = f3 as u64;

	if (d != 3.5) { return 1; }
	if (i != 3) { return 2; }
	if (u != 3) { return 3; }
	if (f2 != 3.0) { return 4; }
	if (f3 != 3.0) { return 5; }
	if (u2 != 3) { return 6; }
	return 0;
}

pub fn main() : i64 {
	if ((f216_main() & 255) != 170) { return 1; }
	if ((f221_main() & 255) != 0) { return 2; }
	if ((f222_main() & 255) != 184) { return 3; }
	if ((f223_main() & 255) != 9) { return 4; }
	if ((f224_main() & 255) != 0) { return 5; }
	if ((f225_main() & 255) != 0) { return 6; }
	return 0;
}
