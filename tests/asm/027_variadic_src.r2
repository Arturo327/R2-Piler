// Variadic extern functions: '...' in an extern declaration lets the call site
// pass any number of extra arguments (printf/snprintf work end to end).
extern fn printf (fmt : ptr i8, ...) : i32;
extern fn snprintf (buf : ptr i8, n : u64, fmt : ptr i8, ...) : i32;
extern fn strcmp (a : ptr i8, b : ptr i8) : i32;

pub fn f152_main () : i64 {
	arr buf : i8[64];
	var n : i32 = snprintf(buf, 64, "%d-%s-%c-%lld", 42, "ok", 'x', 7);

	if (n != 9) { return 1; }
	if (strcmp(buf, "42-ok-x-7") != 0) { return 2; }
	n = snprintf(buf, 64, "%d %d %d %d %d %d %d %d %d", 1, 2, 3, 4, 5, 6, 7, 8, 9);
	if (n != 17) { return 3; }
	if (strcmp(buf, "1 2 3 4 5 6 7 8 9") != 0) { return 4; }
	if (printf("variadic ok\n") != 12) { return 5; }
	return 0;
}

// Go-style variadics: the extras become a slice inside the callee. Covers no
// extras, one extra, several extras, struct and fixed-array elements, a fixed
// parameter before the variadic one, and more than six arguments (the array
// itself is one pointer, so the callee still sees two slots).
struct f153_P { x : i64; y : i64; }

fn f153_sum (rest : ...i64) : i64 {
	var s : i64 = 0;
	for (var i : rest) { s += rest[i]; }
	return s;
}

fn f153_total (ps : ...f153_P) : i64 {
	var s : i64 = 0;
	for (var i : ps) { s += ps[i].x * ps[i].y; }
	return s;
}

fn f153_pairs (vs : ...i64[2]) : i64 {
	var s : i64 = 0;
	for (var i : vs) { s += vs[i][0] + vs[i][1]; }
	return s;
}

fn f153_count (tag : i64, rest : ...i32) : i64 { return tag * 100 + rest.len; }

pub fn f153_main () : i64 {
	arr a : i64[2] = {3, 4};
	arr b : i64[2] = {5, 6};
	var r : i64 = 0;
	r += f153_sum();
	r += f153_sum(5);
	r += f153_sum(1, 2, 3, 4);
	r += f153_total({.x = 1, .y = 2} as f153_P, {.x = 3, .y = 4} as f153_P);
	r += f153_pairs(a, b);
	r += f153_count(1, 1, 2, 3);
	r += f153_sum(1, 2, 3, 4, 5, 6, 7, 8, 9, 10);
	return r;
}

arr f154_ga : i64[3] = {1, 2, 3};

fn f154_sum (rest : ...i64) : i64 {
	var total : i64 = 0;

	for (var i : rest) total += rest[i];
	return total;
}

fn f154_forward (s : i64[]) : i64 { return f154_sum(s...); }
fn f154_make () : i64[] { return f154_ga; }

pub fn f154_main () : i64 {
	arr vals : i64[4] = {1, 2, 3, 4};

	if (f154_forward(vals) != 10) return 1;
	if (f154_sum(f154_make()...) != 6) return 2;
	if (f154_sum() != 0) return 3;
	if (f154_sum(5, 6) != 11) return 4;
	return 42;
}

struct f155_Box { v : any; }

fn f155_kind (a : any) : i64 {
	if (a.tag == "i64") return 1;
	if (a.tag == "i8") return 2;
	if (a.tag == "u8") return 3;
	if (a.tag == "string") return 4;
	if (a.tag == "nil") return 5;
	return 0;
}

fn f155_total (rest : ...any) : i64 {
	var f155_total : i64 = 0;

	for (var i : rest) f155_total += rest[i] as i64;
	return f155_total;
}

fn f155_fwd (s : any[]) : i64 { return f155_total(s...); }

pub fn f155_main () : i64 {
	var a : any = 41;
	var n : i8 = -2;
	var b : any = n;
	var box : f155_Box = {.v = 3};
	var u : u8 = 7;
	arr vals : any[2] = {5, 6};

	if (f155_kind(a) != 1) return 1;
	if ((a as i64) != 41) return 2;
	if (f155_kind(b) != 2) return 3;
	if (b.value != -2) return 4;
	if ((box.v as i64) != 3) return 5;
	if (f155_kind(u) != 3) return 6;
	if (f155_kind("hi") != 4) return 7;
	if (f155_kind(NULL) != 5) return 8;
	if (f155_total(1, 2) != 3) return 9;
	if (f155_fwd(vals) != 11) return 10;
	return 42;
}

fn f157_add (rest : ...i32) : i32 {
	var t : i32 = 0;

	for (var i : rest) t += rest[i];
	return t;
}

fn f157_total (rest : ...any) : i64 {
	var t : i64 = 0;

	for (var i : rest) t += rest[i] as i64;
	return t;
}

fn f157_fwd (a : i32[3]) : i32 { return f157_add(a...); }

arr f157_gx : i32[3] = {10, 20, 12};

pub fn f157_main () : i64 {
	arr x : i32[5] = {1, 2, 3, 4, 5};
	arr m : i32[2][3] = {{1, 2, 3}, {4, 5, 6}};
	arr v : any[2] = {3, 4};

	if (f157_add(x...) != 15) return 1;
	if (f157_add(f157_gx...) != 42) return 2;
	if (f157_add(m[1]...) != 15) return 3;
	if (f157_total(v...) != 7) return 4;
	if (f157_fwd(f157_gx) != 42) return 5;
	return 42;
}

extern fn malloc (n : u64) : own ptr void;

pub fn f278_main () : i64 {
	var p : ptr i8 = malloc (4);
	p[0] = 65;
	p[1] = 0;
	var n : i64 = printf ("%s-%p", p, p);
	return n > 0 ? 0 : 9;
}

pub fn main() : i64 {
	if ((f152_main() & 255) != 0) { return 1; }
	if ((f153_main() & 255) != 205) { return 2; }
	if ((f154_main() & 255) != 42) { return 3; }
	if ((f155_main() & 255) != 42) { return 4; }
	if ((f157_main() & 255) != 42) { return 5; }
	if ((f278_main() & 255) != 0) { return 6; }
	return 0;
}
