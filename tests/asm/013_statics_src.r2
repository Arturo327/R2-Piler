var f109_g : i64 = 7;

fn f109_counter() : i64 {
	static var x : i64 = 0;

	x = x + 1;
	return x;
}

fn f109_zero() : i64 {
	static var z : i64;

	return z;
}

fn f109_bumpz() : i64 {
	static var z : i64 = 5;

	z = z + 1;
	return z;
}

fn f109_other() : i64 {
	static var x : i64 = 100;

	x = x + 1;
	return x;
}

fn f109_arrsum() : i64 {
	static arr a : i64[3] = {1, 2, 3};

	a[0] = a[0] + 1;
	return a[0] + a[1] + a[2];
}

fn f109_ptrstatic() : i64 {
	static var p : ptr i64 = $f109_g;

	return @p;
}

fn f109_nullstatic() : i64 {
	static var q : ptr i64 = NULL;

	if (q != NULL) { return 1; }
	return 0;
}

fn f109_blockstat() : i64 {
	var r : i64;

	{
		static var y : i64 = 10;
		y = y + 1;
		r = y;
	}
	return r;
}

fn f109_addrstat() : i64 {
	static var s : i64 = 30;
	var p : ptr i64 = $s;

	@p = @p + 1;
	return @p;
}

fn f109_strstat() : i64 {
	static arr s : i8[4] = "abc";

	s[0] = 65;
	var r : i64 = s[0];

	r = r + s[1];
	return r;
}

pub fn f109_main() : i64 {
	if (f109_counter() != 1) { return 1; }
	if (f109_counter() != 2) { return 2; }
	if (f109_counter() != 3) { return 3; }
	if (f109_zero() != 0) { return 4; }
	if (f109_bumpz() != 6) { return 5; }
	if (f109_bumpz() != 7) { return 6; }
	if (f109_other() != 101) { return 7; }
	if (f109_other() != 102) { return 8; }
	if (f109_arrsum() != 7) { return 9; }
	if (f109_arrsum() != 8) { return 10; }
	if (f109_ptrstatic() != 7) { return 11; }
	if (f109_nullstatic() != 0) { return 12; }
	if (f109_blockstat() != 11) { return 13; }
	if (f109_blockstat() != 12) { return 14; }
	if (f109_addrstat() != 31) { return 15; }
	if (f109_addrstat() != 32) { return 16; }
	if (f109_strstat() != 163) { return 17; }
	if (f109_strstat() != 163) { return 18; }
	return 0;
}

var f112_g : i64 = f112_f();

fn f112_f() : i64 {
	static var s : i64 = 5;
	static var t : i64 = 6;

	return s + t;
}

pub fn f112_main() : i64 {
	if (f112_g != 11) { return 1; }
	return 0;
}

fn f113_h(q : ptr i64) : i64 {
	return @q;
}

fn f113_readg() : i64 {
	return @$f113_g3;
}

var f113_p : ptr i64 = $f113_g1;
var f113_x1 : i64 = @f113_p;
var f113_x2 : i64 = f113_h($f113_g2);
var f113_x3 : i64 = f113_readg();
var f113_g1 : i64 = 5;
var f113_g2 : i64 = 6;
var f113_g3 : i64 = 7;

pub fn f113_main() : i64 {
	if (f113_x1 != 0) { return 1; }
	if (f113_x2 != 0) { return 2; }
	if (f113_x3 != 0) { return 3; }
	if (@f113_p != 5) { return 4; }
	if (@$f113_g2 != 6) { return 5; }
	if (@$f113_g3 != 7) { return 6; }
	return 0;
}

pub fn main() : i64 {
	if ((f109_main() & 255) != 0) { return 1; }
	if ((f112_main() & 255) != 0) { return 2; }
	if ((f113_main() & 255) != 0) { return 3; }
	return 0;
}
