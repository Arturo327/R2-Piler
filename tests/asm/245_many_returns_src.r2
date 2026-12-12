from "stdlib" import malloc, free;

fn f () : i64, i64, i64, i64, own ptr i64, own ptr i64, own ptr i64, own ptr i64, own ptr i64, own ptr i64 {
	var a : ptr i64 = malloc(8) as ptr i64;
	var b : ptr i64 = malloc(8) as ptr i64;
	var c : ptr i64 = malloc(8) as ptr i64;
	var d : ptr i64 = malloc(8) as ptr i64;
	var e : ptr i64 = malloc(8) as ptr i64;
	var g : ptr i64 = malloc(8) as ptr i64;
	@a = 1;
	@b = 2;
	@c = 3;
	@d = 4;
	@e = 5;
	@g = 6;
	return 0, 0, 0, 0, a, b, c, d, e, g;
}

pub fn main () : i64 {
	var w : i64;
	var x : i64;
	var y : i64;
	var z : i64;
	var a : ptr i64;
	var b : ptr i64;
	var c : ptr i64;
	var d : ptr i64;
	var e : ptr i64;
	var g : ptr i64;
	w, x, y, z, a, b, c, d, e, g = f();
	return w + x + y + z + @a + @b + @c + @d + @e + @g - 21;
}
