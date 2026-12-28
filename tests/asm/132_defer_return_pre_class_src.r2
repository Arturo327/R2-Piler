var p132_ev : i64 = 0;

fn p132_add (v : i64) : void { p132_ev = p132_ev * 10 + v; }

class p132_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p132_ev = p132_ev * 10 + self.x; }
}

class p132_C16 {
	x : i64;
	y : i64;
	init (self, v : i64) { self.x = v; self.y = v + 1; }
	destroy (self) { p132_ev = p132_ev * 10 + self.x + self.y; }
}

fn p132_make_cond (flag : i64) : p132_C {
	var c : p132_C = p132_C(5);
	if (flag != 0) { defer (c) p132_add(9); }
	return c;
}

fn p132_make_two () : p132_C {
	var c : p132_C = p132_C(5);
	defer (c) p132_add(1);
	defer (c) p132_add(2);
	return c;
}

fn p132_make_c16 (flag : i64) : p132_C16 {
	var c : p132_C16 = p132_C16(5);
	if (flag != 0) { defer (c) p132_add(9); }
	return c;
}

fn p132_case_cond (flag : i64) : i64 {
	p132_ev = 0;
	var d : p132_C = p132_make_cond(flag);
	var x : i64 = d.x;
	if (x != 5 || p132_ev != 0) return 1;
	var y : i64 = d.x;
	if (y != 5) return 2;
	if (p132_ev != (flag != 0 ? 95 : 5)) return 3;
	return 0;
}

fn p132_case_two () : i64 {
	p132_ev = 0;
	var d : p132_C = p132_make_two();
	var x : i64 = d.x;
	if (x != 5 || p132_ev != 0) return 1;
	var y : i64 = d.x;
	if (y != 5 || p132_ev != 215) return 2;
	return 0;
}

fn p132_case_c16 (flag : i64) : i64 {
	p132_ev = 0;
	var d : p132_C16 = p132_make_c16(flag);
	var x : i64 = d.x;
	if (x != 5 || p132_ev != 0) return 1;
	var y : i64 = d.y;
	if (y != 6) return 2;
	if (p132_ev != (flag != 0 ? 101 : 11)) return 3;
	return 0;
}

fn p132_case_temp () : i64 {
	p132_ev = 0;
	var x : i64 = p132_make_cond(1).x;
	if (x != 5 || p132_ev != 95) return 1;
	return 0;
}

pub fn main () : i64 {
	if (p132_case_cond(1) != 0) return 1;
	if (p132_case_cond(0) != 0) return 2;
	if (p132_case_two() != 0) return 3;
	if (p132_case_c16(1) != 0) return 4;
	if (p132_case_c16(0) != 0) return 5;
	if (p132_case_temp() != 0) return 6;
	return 0;
}
