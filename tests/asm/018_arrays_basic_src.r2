extern fn strlen(s : ptr i8) : u64;

arr f096_g : i32[4] = {7, 8, 9, 10};
arr f096_gs : i8[8] = "hi";
arr f096_gz : i64[3];

pub fn f096_main() : i64 {
	arr a : i32[4] = {1, 2, 3, 4};
	arr s : i8[8] = "ok";
	var i : i64 = 0;
	var sum : i64 = 0;

	while (i < 1000) {
		sum += (a[i % 4] as i64);
		i++;
	}
	if (sum != 2500) { return 1; }
	a[0] += 10;
	a[1]++;
	if (a[0] != 11) { return 2; }
	if (a[1] != 3) { return 3; }
	var n : i64 = a.len;
	var sz : i64 = sizeof(a);
	if (n != 4) { return 4; }
	if (sz != 16) { return 5; }
	if (s[2] != 0 || s[1] != 107) { return 6; }
	if (f096_gs[2] != 0 || f096_gs[1] != 105) { return 7; }
	f096_gz[2] = 30;
	if (f096_gz[2] != 30 || f096_gz[0] != 0) { return 8; }
	if (f096_g[0] != 7 || f096_g[3] != 10) { return 9; }
	var gl : i64 = f096_g.len + f096_gs.len + f096_gz.len;
	if (gl != 15) { return 10; }
	if (strlen(s) != 2 || strlen(f096_gs) != 2) { return 11; }
	return 0;
}

fn f097_total(v : i32[]) : i64 {
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < v.len) {
		s += (v[i] as i64);
		i++;
	}
	return s;
}

fn f097_bump(p : ptr i32) : void {
	p[0] += 1;
	p[1] += 2;
}

fn f097_relay(v : i32[]) : i64 {
	return f097_total(v) + v.len;
}

fn f097_spread(a : i32[], b : i32[], c : i32[], d : i32[], x : i64, y : i64) : i64 {
	return (a.len + b.len + c.len + d.len + x + y
		+ (a[0] as i64) + (b[0] as i64) + (c[0] as i64) + (d[0] as i64));
}

pub fn f097_main() : i64 {
	arr a : i32[3] = {1, 2, 3};
	arr b : i32[2] = {4, 5};
	arr c : i32[1] = {6};
	arr d : i32[4] = {7, 8, 9, 10};
	var p : ptr i32 = a;
	var k : i64 = 0;
	var acc : i64 = 0;

	p[0] = 10;
	f097_bump(a);
	f097_bump($a[0]);
	if (a[0] != 12 || a[1] != 6) { return 1; }
	if (f097_total(a) != 21) { return 2; }
	if (f097_relay(a) != 24) { return 3; }
	if (f097_spread(a, b, c, d, 100, 200) != 339) { return 4; }
	while (k < 250) {
		acc += f097_relay(a);
		k++;
	}
	if (acc != 6000) { return 5; }
	return 0;
}

arr f098_g8 : i8[4] = {1, 2, 3, 4};
arr f098_g16 : i16[4] = {10, 20, 30, 40};
arr f098_g64 : i64[4] = {100, 200, 300, 400};

fn f098_tail(v : i32[]) : i64 {
	var p : ptr i32 = v + 2;
	var q : ptr i32 = 2 + v;
	var r : ptr i32 = v - 1;
	var d : i64 = (v + 3) - v;

	if (p[0] != 3) { return 1; }
	if (q[0] != 3) { return 2; }
	if (r[1] != 1) { return 3; }
	if (d != 3) { return 4; }

	return (p[0] as i64) + (q[0] as i64) + (r[1] as i64) + d;
}

pub fn f098_main() : i64 {
	arr a : i32[4] = {1, 2, 3, 4};
	var i : i64 = 0;
	var sum : i64 = 0;
	var p : ptr i32 = a + 2;
	var q : ptr i32 = 2 + a;
	var r : ptr i32 = a - 1;
	var d : i64 = (a + 3) - a;
	var b8 : ptr i8 = f098_g8 + 1;
	var b16 : ptr i16 = 1 + f098_g16;
	var b64 : ptr i64 = f098_g64 + 2;
	var e64 : i64 = (f098_g64 + 3) - f098_g64;

	if (p[0] != 3) { return 5; }
	if (q[0] != 3) { return 6; }
	if (r[1] != 1) { return 7; }
	if (d != 3) { return 8; }
	if (b8[0] != 2) { return 9; }
	if (b16[0] != 20) { return 10; }
	if (b64[0] != 300) { return 11; }
	if (e64 != 3) { return 12; }
	if (f098_tail(a) != 10) { return 13; }

	while (i < 1000) {
		sum += ((a + (i % 4))[0] as i64);
		i++;
	}
	if (sum != 2500) { return 14; }
	return 0;
}


arr f099_g : i32[3] = {7, 8, 9};

fn f099_sum3(x : i32[3]) : i64 {
	return (x[0] as i64) + (x[1] as i64) + (x[2] as i64) + x.len;
}

fn f099_bump(x : i32[4]) : void {
	var i : i64 = 0;

	while (i < x.len) {
		x[i] += 1;
		i++;
	}
}

fn f099_relay(x : i32[3]) : i64 {
	return f099_sum3(x);
}

fn f099_total(v : i32[]) : i64 {
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < v.len) {
		s += (v[i] as i64);
		i++;
	}
	return s;
}

fn f099_via_slice(x : i32[3]) : i64 {
	return f099_total(x);
}

fn f099_via_ptr(x : i32[3]) : i64 {
	var p : ptr i32 = x;

	return p[1] as i64;
}

fn f099_many(a : i32[3], b : i32[3], c : i32[3], d : i32[3], e : i32[3],
		f : i32[3], h : i32[3], n : i64) : i64 {
	return (a[0] as i64) + (b[0] as i64) + (c[0] as i64) + (d[0] as i64)
		+ (e[0] as i64) + (f[0] as i64) + (h[0] as i64) + n;
}

pub fn f099_main() : i64 {
	arr a : i32[3] = {1, 2, 3};
	arr b : i32[3] = {4, 5, 6};
	arr c : i32[4] = {0, 0, 0, 0};
	arr txt : i8[4] = "ok";
	var i : i64 = 0;
	var acc : i64 = 0;
	var dim : i64 = a.len;
	var bytes : i64 = sizeof(a);
	var elem : i64 = sizeof(a[0]);

	if (f099_sum3(a) != 9) { return 1; }
	if (f099_sum3(f099_g) != 27) { return 2; }
	if (f099_relay(b) != 18) { return 3; }
	if (f099_via_slice(a) != 6) { return 4; }
	if (f099_via_ptr(f099_g) != 8) { return 5; }
	if (dim != 3) { return 6; }
	if (bytes != 12) { return 7; }
	if (elem != 4) { return 8; }

	f099_bump(c);
	if (c[0] != 1) { return 9; }
	if (c[3] != 1) { return 10; }
	if (c[1] != 1 || c[2] != 1) { return 11; }
	if (f099_many(a, a, b, b, a, a, b, 100) != 116) { return 12; }
	if (f099_many(f099_g, a, b, b, a, a, b, 0) != 22) { return 13; }

	while (i < 1000) {
		acc += f099_sum3(a) + (b[0] as i64);
		i++;
	}
	if (acc != 13000) { return 14; }
	if (strlen(txt) != 2) { return 15; }
	return 0;
}

fn f103_take_u8(x : u8) : u8 { return x; }
fn f103_take_i32(x : i32) : i32 { return x; }

fn f103_narrows(v : i32[]) : i64 {
	var a : u8 = v.len;
	var b : i8 = v.len;
	var c : i16 = v.len;
	var d : u16 = v.len;
	var e : i32 = v.len;
	var f : i64 = v.len;

	return (a as i64) + (b as i64) + (c as i64) + (d as i64) + (e as i64) + f;
}

fn f103_passes(v : i32[]) : i64 {
	var a : u8 = f103_take_u8(v.len);
	var b : i32 = f103_take_i32(v.len);

	return (a as i64) + (b as i64);
}

fn f103_returns(v : i32[]) : i16 { return v.len; }

fn f103_mixed(v : i32[], n : i32) : i32 { return v.len + n; }

fn f103_loops(v : i32[]) : i64 {
	var i : i32 = 0;

	while (i < v.len) {
		i++;
	}
	return i as i64;
}

fn f103_indexes(v : i32[]) : i64 { return v[v.len - 1] as i64; }

pub fn f103_main() : i64 {
	arr big : i32[300];
	arr small : i32[3] = {10, 20, 30};
	var t : i64 = 0;

	t += f103_narrows(big);
	t += f103_narrows(small);
	t += f103_passes(small);
	t += f103_returns(small) as i64;
	t += f103_mixed(big, 7) as i64;
	t += f103_loops(small);
	t += f103_indexes(small);
	if (t != 1655) { return 1; }
	return 0;
}

fn f197_f(x : i64[], v : i64[]) : i64 { x = v; return x.len; }
pub fn f197_main() : i64 {
    arr a : i64[2] = {7, 8};
    arr b : i64[3] = {1, 2, 3};
    return f197_f(a, b);
}

pub fn main() : i64 {
	if ((f096_main() & 255) != 0) { return 1; }
	if ((f097_main() & 255) != 0) { return 2; }
	if ((f098_main() & 255) != 0) { return 3; }
	if ((f099_main() & 255) != 0) { return 4; }
	if ((f103_main() & 255) != 0) { return 5; }
	if ((f197_main() & 255) != 3) { return 6; }
	return 0;
}
