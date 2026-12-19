arr f104_glob : i32[4] = { 1, 2, 3, 4 };
arr f104_mat : i32[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };

fn f104_suma (v : i32[]) : i32
{
	var total : i32 = 0;

	for (var i : i64 : v)
		total += v[i];

	return total;
}

pub fn f104_main () : i64
{
	arr local : i32[5] = { 10, 20, 30, 40, 50 };
	var t : i64 = 0;
	var i : i64;

	for (var a : i64 : local)
		t += local[a] as i64;

	for (var b : local)
		t += local[b] as i64;

	for (i : f104_glob)
		t += f104_glob[i] as i64;

	for (i : f104_mat) {
		for (var j : f104_mat[i])
			t += f104_mat[i][j] as i64;
	}

	t += f104_suma(local) as i64;

	if (t != 481) { return 1; }
	return 0;
}

fn f111_by_index() : i64 {
	arr a : i64[4] = {3, 4, 5, 6};
	arr k : i64[1] = {0};
	var s : i64 = 0;

	for (k[0] : a) {
		s = s + a[k[0]];
	}
	return s;
}

fn f111_by_deref() : i64 {
	arr a : i64[3] = {7, 8, 9};
	arr v : i64[2] = {0, 0};
	var p : ptr i64 = v;
	var s : i64 = 0;

	for (@(p + 1) : a) {
		s = s + a[@(p + 1)];
	}
	return s + v[1];
}

pub fn f111_main() : i64 {
	if (f111_by_index() != 18) { return 1; }
	if (f111_by_deref() != 27) { return 2; }
	return 0;
}

arr f158_g : i32[] = {3, 4, 5, 6};
arr f158_gm : i32[][] = {{1, 2}, {2, 3}, {3, 4}};

pub fn f158_main() : i64 {
	arr a : i32[] = {3, 4, 5, 6};
	arr m : i32[][] = {{1, 2}, {3, 4}, {5, 6}};
	arr n : i32[3][] = {{1, 2}, {4, 5}, {6, 7}};
	arr o : i32[][3] = {{1, 2, 3}, {4, 5, 6}};
	arr s : i8[] = "hola";
	static arr st : i64[] = {1, 2, 3, 4};
	var la : i64 = a.len;
	var lm : i64 = m.len;
	var lr : i64 = m[0].len;
	var ln : i64 = n.len;
	var lo : i64 = o.len;
	var ls : i64 = s.len;
	var lst : i64 = st.len;
	var lg : i64 = f158_g.len;
	var lgm : i64 = f158_gm[2].len;

	if (la != 4) { return 1; }
	if (lm != 3) { return 2; }
	if (lr != 2) { return 3; }
	if (m[2][1] != 6) { return 4; }
	if (ln != 3) { return 5; }
	if (n[1][1] != 5) { return 6; }
	if (lo != 2) { return 7; }
	if (o[1][2] != 6) { return 8; }
	if (ls != 5) { return 9; }
	if (s[4] != 0) { return 10; }
	if (lst != 4) { return 11; }
	if (st[3] != 4) { return 12; }
	if (lg != 4) { return 13; }
	if (lgm != 2) { return 14; }
	if (f158_gm[2][1] != 4) { return 15; }
	if (a[0] + a[3] != 9) { return 16; }
	return 0;
}

struct f159_P {
	x : i32;
	y : i32;
}

struct f159_S { a : i32[4]; }

arr f159_g : i32[6] = {[3] = 5, [5] = 3};
arr f159_gm : i32[][] = {[1][2] = 7, [0][0] = 1};
var f159_gs : f159_S = {.a = {[2] = 9}};
arr f159_gt : i8[2][4] = {[1] = "hi"};

pub fn f159_main() : i64 {
	arr a : i32[6] = {[3] = 5, [5] = 3};
	arr m : i32[2][3] = {[1][2] = 7, [0][0] = 1};
	arr n : i32[3][3] = {[2] = {1, 2, 3}, [0] = {4, 5, 6}};
	arr s : i8[2][4] = {[1] = "hi"};
	arr p : f159_P[3] = {[1] = {.x = 5}};
	static arr st : i32[4] = {[2] = 9};
	var sv : f159_S = {.a = {[2] = 9}};
	arr q : i32[2][2] = {[1] = {[0] = 5}};
	var lg : i64 = f159_g.len;
	var lgi : i64 = f159_gm.len;
	var lr : i64 = f159_gm[0].len;

	if (a[3] != 5 || a[5] != 3) { return 1; }
	if (a[0] + a[1] + a[2] + a[4] != 0) { return 2; }
	if (m[0][0] != 1 || m[1][2] != 7) { return 3; }
	if (m[0][1] + m[1][0] + m[0][2] + m[1][1] != 0) { return 4; }
	if (n[0][0] != 4 || n[0][2] != 6 || n[2][0] != 1 || n[2][2] != 3) { return 5; }
	if (n[1][0] + n[1][1] + n[1][2] != 0) { return 6; }
	if (s[1][0] != 104 || s[1][1] != 105 || s[1][2] != 0 || s[1][3] != 0) { return 7; }
	if (s[0][0] + s[0][1] + s[0][2] + s[0][3] != 0) { return 8; }
	if (p[1].x != 5 || p[1].y != 0 || p[0].x != 0 || p[2].x != 0) { return 9; }
	if (st[2] != 9 || st[0] + st[1] + st[3] != 0) { return 10; }
	if (sv.a[2] != 9 || sv.a[0] + sv.a[1] + sv.a[3] != 0) { return 11; }
	if (lg != 6 || f159_g[3] != 5 || f159_g[5] != 3 || f159_g[0] + f159_g[1] + f159_g[2] + f159_g[4] != 0) { return 12; }
	if (lgi != 2 || lr != 3 || f159_gm[1][2] != 7 || f159_gm[0][0] != 1) { return 13; }
	if (f159_gm[0][1] + f159_gm[0][2] + f159_gm[1][0] + f159_gm[1][1] != 0) { return 14; }
	if (f159_gs.a[2] != 9 || f159_gs.a[0] + f159_gs.a[1] + f159_gs.a[3] != 0) { return 15; }
	if (f159_gt[1][0] != 104 || f159_gt[1][1] != 105 || f159_gt[0][0] + f159_gt[1][2] + f159_gt[1][3] != 0) { return 16; }
	if (q[1][0] != 5 || q[0][0] + q[0][1] + q[1][1] != 0) { return 17; }
	return 0;
}

arr f160_g : i32[6] = {10, 20, 30, 40, 50, 60};
arr f160_gm : i32[2][3] = {{1, 2, 3}, {4, 5, 6}};
arr f160_g2 : i32[3][2] = {{1, 2}, {3, 4}, {5, 6}};

fn f160_suma(a : i32[6]) : i64 {
	return (a[0] + a[1] + a[2] + a[3] + a[4] + a[5]) as i64;
}

fn f160_suma_slice(a : i32[]) : i64 {
	var t : i64 = 0;
	var i : i64 = 0;
	while (i < a.len) { t += a[i] as i64; i++; }
	return t;
}

fn f160_primera(m : i32[2][]) : i64 { return m[0][0] as i64; }

pub fn f160_main() : i64 {
	arr local : i32[6] = {1, 2, 3, 4, 5, 6};
	var a : i32[6] = local;
	var b : i32[6] = f160_g;
	var c : i32[6];
	var v : i32[2][3] = f160_gm;
	var x : i32[2][] = f160_gm;
	var y : i32[3][] = f160_g2;
	var z : i32[2][] = x;
	var la : i64 = a.len;
	var sa : i64 = sizeof(a);
	var sx : i64 = sizeof(x);
	var sy : i64 = sizeof(y);
	var ly : i64 = y[0].len;
	var lx : i64 = x.len;

	if (la != 6 || sa != 24 || a[5] != 6) { return 1; }
	if (f160_suma(a) != 21 || f160_suma(b) != 210) { return 2; }
	if (f160_suma_slice(b) != 210 || f160_suma_slice(a) != 21) { return 3; }
	a[3] = 40;
	if (local[3] != 40) { return 4; }
	b[0] = 11;
	if (f160_g[0] != 11) { return 5; }
	c = a;
	if (c[3] != 40 || c[5] != 6) { return 6; }
	c = f160_g;
	if (c[0] != 11 || c[5] != 60) { return 7; }
	c[0] = 12;
	if (f160_g[0] != 12) { return 8; }
	if (v[1][2] != 6) { return 9; }
	v[1][2] = 60;
	if (f160_gm[1][2] != 60) { return 10; }
	if (x[1][2] != 60 || lx != 2 || x[0].len != 3) { return 11; }
	if (sx != 16) { return 12; }
	if (y[2][1] != 6 || ly != 2 || sy != 16) { return 13; }
	x[1][2] = 66;
	if (f160_gm[1][2] != 66) { return 14; }
	if (f160_primera(x) != 1) { return 15; }
	x = f160_gm;
	if (x[1][2] != 66) { return 16; }
	z = x;
	if (z[1][2] != 66) { return 17; }
	var p : ptr i32 = v;
	if (p[5] != 66) { return 18; }
	return 0;
}

pub fn main() : i64 {
	if ((f104_main() & 255) != 0) { return 1; }
	if ((f111_main() & 255) != 0) { return 2; }
	if ((f158_main() & 255) != 0) { return 3; }
	if ((f159_main() & 255) != 0) { return 4; }
	if ((f160_main() & 255) != 0) { return 5; }
	return 0;
}
