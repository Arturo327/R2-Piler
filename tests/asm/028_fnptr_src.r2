fn f161_suma (a : i32, b : i32) : i32
{
	return a + b;
}

fn f161_resta (a : i32, b : i32) : i32
{
	return a - b;
}

pub fn f161_main () : i64
{
	var callback : ptr fn(a : i32, b : i32) : i32 = f161_suma;
	var acc : i32 = callback(4, 5);

	callback = f161_resta;
	acc += callback(9, 4);
	return acc as i64;
}

fn f162_suma (a : i32, b : i32) : i32 { return a + b; }
fn f162_resta (a : i32, b : i32) : i32 { return a - b; }
fn f162_mul (a : i32, b : i32) : i32 { return a * b; }

pub fn f162_main () : i64
{
	arr ops : (ptr fn(a : i32, b : i32) : i32)[3] = {f162_suma, f162_resta, f162_mul};
	arr vals : i32[2] = {8, 3};
	var acc : i32 = 0;

	for (var i : i64 = 0; i < 3; i++)
		acc += ops[i](vals[0], vals[1]);
	return acc as i64;
}

struct f163_Box {
	op : ptr fn() : i32;
	n : i32;
}

fn f163_forty () : i32 { return 40; }

fn f163_add_n (b : ptr f163_Box) : i32
{
	return b.op() + b.n;
}

pub fn f163_main () : i64
{
	var b : f163_Box = {.op = f163_forty, .n = 2};
	var copy : f163_Box = b;
	var p : ptr f163_Box = $copy;

	return (b.op() + p.op() + f163_add_n(p)) as i64;
}

struct f164_P { x : i32; y : i32; }

fn f164_pair (a : i32) : i32, u32
{
	return a + 1, (a * 2) as u32;
}

fn f164_mk (a : i32) : f164_P
{
	return {.x = a, .y = a + 1} as f164_P;
}

pub fn f164_main () : i64
{
	var mp : ptr fn(a : i32) : (i32, u32) = f164_pair;
	var m : ptr fn(a : i32) : f164_P = f164_mk;
	var a, b = mp(5);
	var p : f164_P = m(20);
	return a as i64 + b as i64 + p.x as i64 + p.y as i64;
}

extern fn snprintf (buf : ptr i8, n : i64, fmt : ptr i8, ...) : i32;

pub fn f165_main () : i64
{
	arr buf : i8[32];
	var sp : ptr fn(buf : ptr i8, n : i64, fmt : ptr i8, ...) : i32 = snprintf;
	var n : i32 = sp(buf, 32, "%d-%d", 7, 5);

	return n as i64 + buf[0] as i64;
}

fn f166_one () : i32 { return 1; }

pub fn f166_main () : i64
{
	var p : ptr fn() : i32 = f166_one;
	var v : ptr void = p;
	var q : ptr fn() : i32 = v;
	var acc : i64 = 0;

	if (q == f166_one) acc += 10;
	if (p != NULL) acc += 20;
	if (v == NULL) acc += 40;
	acc += q() as i64;
	acc += sizeof(ptr fn() : i32) as i64;
	return acc;
}

fn f167_suma (a : i32, b : i32) : i32 { return a + b; }

fn f167_call_twice (x : i32) : i32
{
	static var cb : ptr fn(a : i32, b : i32) : i32 = f167_suma;

	return cb(x, x);
}

pub fn f167_main () : i64
{
	return f167_call_twice(3) as i64 + f167_call_twice(4) as i64;
}

pub fn main() : i64 {
	if ((f161_main() & 255) != 14) { return 1; }
	if ((f162_main() & 255) != 40) { return 2; }
	if ((f163_main() & 255) != 122) { return 3; }
	if ((f164_main() & 255) != 57) { return 4; }
	if ((f165_main() & 255) != 58) { return 5; }
	if ((f166_main() & 255) != 39) { return 6; }
	if ((f167_main() & 255) != 14) { return 7; }
	return 0;
}
