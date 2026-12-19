arr f101_gm : i32[2][3] = {{1, 2, 3}, {4, 5, 6}};

fn f101_total(v : i32[]) : i64 {
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < v.len) {
		s += v[i] as i64;
		i++;
	}
	return s;
}

fn f101_sum(m : i32[][]) : i64 {
	var t : i64 = 0;
	var x : i64 = 0;

	while (x < m.len) {
		t += f101_total(m[x]);
		x++;
	}
	return t;
}

fn f101_bump(m : i32[][]) : void {
	m[0][0] += 1;
}

fn f101_desc(v : i32[]) : i64 {
	return sizeof(v) + v.len;
}

fn f101_desc2(m : i32[][]) : i64 {
	return sizeof(m) + sizeof(m[0]) + m.len + m[0].len;
}

pub fn f101_main() : i64 {
	arr m : i32[2][3] = {{1, 2, 3}, {4, 5, 6}};
	arr b : i32[3][2] = {{1, 2}, {3, 4}, {5, 6}};
	arr s : i8[2][4] = {"ab", "cd"};
	arr gz : i64[3][2] = {{1, 2}, {3, 4}, {5, 6}};
	var n : i64 = m.len;
	var c : i64 = m[0].len;
	var z : i64 = sizeof(m) + sizeof(m[0]) + sizeof(m[0][0]);
	var t : i64 = f101_sum(m);
	var f : i64 = f101_total(m[1]);
	var w : i64 = b[2][1] + b[2].len;
	var k : i64 = 0;
	var acc : i64 = 0;

	if (n != 2 || c != 3 || z != 40) { return 1; }
	var ds : i64 = f101_desc(m[0]) + f101_desc2(m);
	if (ds != 64) { return 12; }
	if (t != 21 || f != 15) { return 2; }
	if (w != 8) { return 3; }
	if (f101_sum(b) != 21 || f101_total(b[1]) != 7) { return 4; }
	if (f101_gm[1][2] != 6 || f101_sum(f101_gm) != 21) { return 5; }
	if (s[0][0] != 97 || s[1][1] != 100 || s[0][3] != 0) { return 6; }

	m[0][1] += 10;
	m[1][2]++;
	var p : ptr i32 = $m[1][1];
	@p = 50;
	if (f101_sum(m) != 1 + 12 + 3 + 4 + 50 + 7) { return 7; }
	if (@p != 50) { return 8; }
	f101_bump(m);
	if (m[0][0] != 2) { return 9; }

	gz[2][1] = 30;
	gz[0][0] = 7;
	if (gz[2][1] != 30 || gz[1][0] != 3) { return 10; }

	while (k < 1000) {
		acc += m[k % 2][0] as i64;
		k++;
	}
	if (acc != 3000) { return 11; }
	return 0;
}

arr f102_gm : i32[2][2][3] = {{{1, 2, 3}, {4, 5, 6}}, {{7, 8, 9}, {10, 11, 12}}};

fn f102_sum(v : i32[]) : i64 {
	var s : i64 = 0;
	var i : i64 = 0;

	while (i < v.len) {
		s += v[i] as i64;
		i++;
	}
	return s;
}

fn f102_row2(v : i32[][]) : i64 {
	return f102_sum(v[0]) * 100 + f102_sum(v[1]) * 10 + v[0].len;
}

fn f102_cube(v : i32[][][]) : i64 {
	return f102_row2(v[0]) * 10000 + f102_row2(v[1]) * 1000 + v[0][0].len;
}

fn f102_deep(w : i32[][][][]) : i64 {
	return w.len * 100 + w[0].len * 10 + w[0][0].len;
}

pub fn f102_main() : i64 {
	arr m : i32[2][2][3] = {{{1, 2, 3}, {4, 5, 6}}, {{7, 8, 9}, {10, 11, 12}}};
	arr q : i32[1][2][3][4] = {{{{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}},
		{{13, 14, 15, 16}, {17, 18, 19, 20}, {21, 22, 23, 24}}}};
	var a : i64 = m.len;
	var b : i64 = m[1].len;
	var c : i64 = m[1][0].len;
	var z : i64 = sizeof(m) + sizeof(m[0]) + sizeof(m[0][0]);
	var x : i64 = m[0][1][2] + m[1][1][0] + f102_gm[1][0][1];
	var t : i64 = f102_cube(m) + f102_cube(f102_gm);
	var r : i64 = f102_row2(m[1]) + f102_sum(m[1][0]);
	var d : i64 = f102_deep(q) + q[0][1][2][3] + sizeof(q);
	var k : i64 = 0;
	var acc : i64 = 0;

	if (a != 2 || b != 2 || c != 3 || z != 84) { return 1; }
	if (x != 6 + 10 + 8) { return 2; }
	if (t != 10263003 * 2) { return 3; }
	if (r != 2733 + 24) { return 4; }
	if (d != 123 + 24 + 96) { return 5; }

	m[0][0][0] = 100;
	m[1][1][2] += 5;
	var lhs : i64 = f102_sum(m[0][0]);
	if (lhs != 105 || m[1][1][2] != 17) { return 6; }

	var p : ptr i32 = m;
	@p = 42;
	if (m[0][0][0] != 42) { return 7; }

	while (k < 1000) {
		acc += m[k % 2][0][0] as i64;
		k++;
	}
	if (acc != (42 + 7) * 500) { return 8; }
	return 0;
}

/* Slices con dimensiones mezcladas: cada dimension escrita es estatica y
   cada `[]` es una longitud runtime que viaja en el f105_descriptor tras el
   puntero. Las sumas hechas por el parametro mixto se comparan con la misma
   suma hecha por el array concreto (diferencial: un stride mal calculado no
   coincidiria). */

fn f105_suma_fin (m : i32[2][3][]) : i64
{
	var t : i64 = 0;
	var k : i64 = 0;

	while (k < m[1][2].len) { t += m[1][2][k] as i64; k++; }
	return t;
}

fn f105_suma_medio (m : i32[2][][4]) : i64
{
	var t : i64 = 0;
	var i : i64 = 0;

	while (i < m[0].len) {
		var j : i64 = 0;
		while (j < m[0][i].len) { t += m[1][i][j] as i64; j++; }
		i++;
	}
	return t;
}

fn f105_suma_principio (m : i32[][2][3]) : i64
{
	var t : i64 = 0;
	var i : i64 = 0;

	while (i < m.len) {
		var j : i64 = 0;
		while (j < m[i].len) {
			var k : i64 = 0;
			while (k < m[i][j].len) { t += m[i][j][k] as i64; k++; }
			j++;
		}
		i++;
	}
	return t;
}

/* f105_escribe a traves del parametro mixto: el caller ve el cambio */
fn f105_escribe (m : i32[][3]) : i64
{
	m[1][2] = 60;
	return m[1][2] as i64;
}

fn f105_suma_fila (v : i32[]) : i64 { return (v[0] + v[1] + v[2]) as i64; }

/* una fila de un mixto pasa como slice: ptr + la longitud de la dimension
   estatica de esa fila */
fn f105_pasa_fila (m : i32[][3]) : i64 { return f105_suma_fila(m[1]); }

fn f105_dims (m : i32[2][][4]) : i64
{
	return m[0].len * 100 + m[0][0].len + m[1][m[0].len - 1][m[0][0].len - 1];
}

/* sizeof de un tipo con dimensiones dinamicas es el del f105_descriptor */
fn f105_descriptor (m : i32[][3], n : i32[2][], s : i32[][]) : i64
{
	return (sizeof(m) as i64) + (sizeof(n) as i64) + (sizeof(s) as i64)
			+ m[0][0] as i64 + n[0][0] as i64 + s[0][0] as i64;
}

pub fn f105_main () : i64
{
	arr a : i32[2][3][2] = {
		{ {1,2}, {3,4}, {5,6} },
		{ {7,8}, {9,10}, {11,12} },
	};
	arr b : i32[2][5][4];
	arr c : i32[3][2][3];
	arr d : i32[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
	var t : i64 = 0;
	var esperado : i64 = 0;
	var i : i64;

	i = 0;
	while (i < 2) {
		var j : i64 = 0;
		while (j < 5) {
			var k : i64 = 0;
			while (k < 4) { b[i][j][k] = (i * 100 + j * 10 + k) as i32; k++; }
			j++;
		}
		i++;
	}
	i = 0;
	while (i < 3) {
		var j : i64 = 0;
		while (j < 2) {
			var k : i64 = 0;
			while (k < 3) { c[i][j][k] = (i * 100 + j * 10 + k) as i32; k++; }
			j++;
		}
		i++;
	}

	t = f105_suma_fin(a);
	esperado = 0;
	i = 0;
	while (i < 2) { esperado += a[1][2][i] as i64; i++; }
	if (t != esperado) return 1;

	t = f105_suma_medio(b);
	esperado = 0;
	i = 0;
	while (i < 5) {
		var j : i64 = 0;
		while (j < 4) { esperado += b[1][i][j] as i64; j++; }
		i++;
	}
	if (t != esperado) return 2;

	t = f105_suma_principio(c);
	esperado = 0;
	i = 0;
	while (i < 3) {
		var j : i64 = 0;
		while (j < 2) {
			var k : i64 = 0;
			while (k < 3) { esperado += c[i][j][k] as i64; k++; }
			j++;
		}
		i++;
	}
	if (t != esperado) return 3;

	if (f105_pasa_fila(d) != 15) return 6;

	if (f105_escribe(d) != 60) return 4;
	if (d[1][2] != 60) return 5;

	t = f105_dims(b);
	esperado = 647;
	if (t != esperado) return 7;

	t = f105_descriptor(d, d, d);
	esperado = 59;
	if (t != esperado) return 8;

	return 0;
}

/* `for` de N dimensiones: un nivel por índice (`f106_mat.len`, `f106_mat[i].len`,
   `f106_mat[i][j].len`, ...). Cada suma hecha con el bucle se compara con la hecha
   a mano con `while`, asi que un nivel mal anidado o un limite mal puesto no
   coinciden. */

arr f106_mat : i32[3][4] = {
	{ 1, 2, 3, 4 },
	{ 5, 6, 7, 8 },
	{ 9, 10, 11, 12 },
};

arr f106_cubo : i32[2][3][2] = {
	{ {1,2}, {3,4}, {5,6} },
	{ {7,8}, {9,10}, {11,12} },
};

fn f106_manual () : i64
{
	var t : i64 = 0;
	var i : i64 = 0;

	while (i < f106_mat.len) {
		var j : i64 = 0;
		while (j < f106_mat[i].len) { t += f106_mat[i][j] as i64; j++; }
		i++;
	}
	return t;
}

fn f106_dos_tipos () : i64
{
	var t : i64 = 0;

	for (var i : i64, j : i64 : f106_mat)
		t += f106_mat[i][j] as i64;
	return t;
}

fn f106_sin_tipos () : i64
{
	var t : i64 = 0;

	for (var i, j : f106_mat)
		t += f106_mat[i][j] as i64;
	return t;
}

fn f106_con_vars () : i64
{
	var t : i64 = 0;
	var i : i64;
	var j : i64;

	for (i, j : f106_mat)
		t += f106_mat[i][j] as i64;
	return t;
}

/* cada elemento se visita exactamente una vez */
fn f106_cuenta () : i64
{
	var n : i64 = 0;

	for (var i : i64, j : i64 : f106_mat)
		n++;
	return n;
}

fn f106_tres_d () : i64
{
	var t : i64 = 0;

	for (var i : i64, j : i64, k : i64 : f106_cubo)
		t += f106_cubo[i][j][k] as i64;
	return t;
}

fn f106_mixto (m : i32[][4]) : i64
{
	var t : i64 = 0;

	for (var i : i64, j : i64 : m)
		t += m[i][j] as i64;
	return t;
}

/* la expresión iterada también puede ser una indexación: `c[1]` es i32[3][2] */
fn f106_sub (c : i32[2][3][2]) : i64
{
	var t : i64 = 0;

	for (var j : i64, k : i64 : c[1])
		t += c[1][j][k] as i64;
	return t;
}

pub fn f106_main () : i64
{
	var esperado : i64 = f106_manual();
	var n : i64 = 12;

	if (f106_dos_tipos() != esperado) return 1;
	if (f106_sin_tipos() != esperado) return 2;
	if (f106_con_vars() != esperado) return 3;
	if (f106_cuenta() != n) return 4;
	if (f106_tres_d() != 78) return 5;
	if (f106_mixto(f106_mat) != esperado) return 6;
	if (f106_sub(f106_cubo) != 57) return 7;

	return 0;
}

fn f178_probe (m : i32[][][]) : i64 {
	var l : i32[][][] = m;

	return l[0].len * 100 + l[0][1].len * 10 + l[2][1].len;
}

fn f178_probe2 (m : i32[][][]) : i64 {
	var l : i32[][][] = m;
	var total : i64 = 0;
	var i : i64 = 0;

	while (i < l.len) {
		total += l[i].len * 100 + l[i][0].len * 10 + l[i][1].len;
		i++;
	}
	return total;
}

pub fn f178_main () : i64 {
	arr x : i32[3][2][4];
	var i : i64 = 0;

	while (i < 3) {
		var j : i64 = 0;
		while (j < 2) {
			var k : i64 = 0;
			while (k < 4) { x[i][j][k] = (i * 100 + j * 10 + k) as i32; k++; }
			j++;
		}
		i++;
	}
	if (f178_probe(x) != 244) return 1;
	if (f178_probe2(x) != 732) return 2;
	if (x[2][1][3] != 213) return 3;
	return 0;
}

pub fn main() : i64 {
	if ((f101_main() & 255) != 0) { return 1; }
	if ((f102_main() & 255) != 0) { return 2; }
	if ((f105_main() & 255) != 0) { return 3; }
	if ((f106_main() & 255) != 0) { return 4; }
	if ((f178_main() & 255) != 0) { return 5; }
	return 0;
}
