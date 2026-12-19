
var f079_base : ptr i64 = $f079_anchor;
var f079_anchor : i64 = 42;

fn f079_diff (a : ptr i64, b : ptr i64) : i64 {
    return a - b;
}

fn f079_bump (p : ptr i64) : ptr i64 {
    p += 2;
    p++;
    return p;
}

fn f079_adv (p : ptr i64, n : i8) : ptr i64 {
    return p + n;
}

fn f079_by (p : ptr i64, n : i16) : ptr i64 {
    p += n;
    return p;
}

pub fn f079_main () : i64 {
    var b : ptr i64 = f079_base;
    var bytes : ptr i8 = b as ptr i8;
    var eight : ptr i64 = (bytes + 8) as ptr i64;
    var up : i64 = ((b + 1) as ptr i8) - (b as ptr i8);
    var neg : i64 = f079_diff(b, eight);
    var many : i64 = (f079_bump(b) as ptr i8) - (b as ptr i8);
    var many_elem : i64 = f079_diff(f079_bump(b), b);
    var nadv : i64 = (f079_adv(b, 2 as i8) as ptr i8) - (b as ptr i8);
    var nby : i64 = (f079_by(b, 3 as i16) as ptr i8) - (b as ptr i8);

    return (f079_diff(eight, b) == 1) + (up == 8) * 2 + (neg == -1) * 4
            + (many == 24) * 8 + (many_elem == 3) * 16
            + (nadv == 16) * 32 + (nby == 24) * 64 + (@f079_base == 42) * 128;
}

var f080_g : i64 = 10;
var f080_gp : ptr i64 = NULL;

fn f080_swap(p : ptr i64, q : ptr i64) {
    var t : i64 = @p;
    @p = @q;
    @q = t;
}

pub fn f080_main() : i64 {
    var x : i64 = 3;
    var y : i64 = 4;
    var p : ptr i64 = $x;
    var q : ptr i64 = $y;

    var nx : i64 = @p;
    @p = @p + 1;
    @p++;
    var pp : ptr i64 = $@p;
    var ppp : ptr ptr i64 = $p;
    var qq : ptr i64 = @ppp;

    var nul : ptr i64 = NULL;
    var is_null : i64 = 0;
    if (nul == NULL) { is_null = 1; }
    if (NULL == NULL) { is_null = is_null + 2; }

    var s : ptr i8 = "hello";
    var t : ptr i8 = "hello";
    var same : i64 = 0;
    if (s == t) { same = 1; }
    if (s != NULL) { same = same + 2; }

    f080_gp = $f080_g;
    @f080_gp = @f080_gp + 5;

    f080_swap(p, q);

    return nx + x + y + is_null + same + f080_g;
}

var f081_g : i64 = 5;
var f081_s : ptr i8 = "abc";
var f081_p : ptr i64 = $f081_g;
var f081_n : ptr i64 = NULL;

pub fn f081_main () : i64 {
    @f081_p = @f081_p + 1;
    var r : i64 = 0;
    if (f081_n == NULL) { r = 1; }
    return f081_g + (@f081_s as i64) - 97 + r;
}

extern fn strlen (s : ptr char) : u64;
extern fn abs (x : i32) : i32;

fn f082_measure (s : ptr char) : u64 {
	return strlen(s);
}

pub fn f082_main () : i64 {
	var n : u64 = f082_measure("hola mundo");
	var d : i32 = abs(-7);
	if (n != 10) { return 1; }
	if (d != 7) { return 2; }
	if (strlen("abc") != 3) { return 3; }
	return 0;
}

extern var optind : i32;

var f083_op : ptr i32 = $optind;

pub fn f083_main () : i64 {
	if (@f083_op != optind) { return 1; }
	optind = 7;
	if (@f083_op != 7) { return 2; }
	optind = optind + 1;
	@f083_op = @f083_op + 1;
	return optind as i64;
}

extern fn malloc (size : u64) : ptr void;
extern fn free (p : ptr void) : void;

pub fn f087_main () : i64 {
	var raw : ptr i8 = malloc(40);
	var p : ptr i64 = raw as ptr i64;
	var i : i64 = 0;

	while (i < 5) {
		p[i] = i + 1;
		i += 1;
	}

	p[0] += 10;
	p[1]++;
	var q : ptr i64 = $p[2];
	@q = 7;

	var r : i64 = p[0] + p[1] + p[2] + p[3] + p[4];
	if (p[3] != @(p + 3)) { free(raw); return 99; }
	if ($p[4] != p + 4) { free(raw); return 98; }
	free(raw);
	return r;
}

extern fn memcpy (dst : ptr void, src : ptr void, n : u64) : ptr void;

fn f100_store(p : ptr i32, v : i32) : i32 {
    @p = v;
    return @p;
}

pub fn f100_main() : i64 {
    var p : ptr i32 = malloc(4);
    var q : ptr i32 = malloc(4);
    var v : ptr void = p;
    @p = 30;
    @q = 12;
    memcpy(q, v, 4);
    var r : i32 = f100_store(v, 30);
    var s : i32 = @q;
    arr a : i32[2] = { 1, 2 };
    arr b : i32[2] = { 0, 0 };
    memcpy(b, a, 8);
    var t : i32 = b[1];
    free(p);
    free(q);
    return (s + r + t) as i64;
}

pub fn main() : i64 {
	if ((f079_main() & 255) != 255) { return 1; }
	if ((f080_main() & 255) != 33) { return 2; }
	if ((f081_main() & 255) != 7) { return 3; }
	if ((f082_main() & 255) != 0) { return 4; }
	if ((f083_main() & 255) != 9) { return 5; }
	if ((f087_main() & 255) != 30) { return 6; }
	if ((f100_main() & 255) != 62) { return 7; }
	return 0;
}
