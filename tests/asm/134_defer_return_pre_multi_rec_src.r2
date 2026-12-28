import "core";

var p134_ev : i64 = 0;

fn p134_add (v : i64) : void { p134_ev = p134_ev * 10 + v; }

class p134_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p134_ev = p134_ev * 10 + self.x; }
}

fn p134_pair (flag : i64) : ptr p134_C, i64 {
	var p : ptr p134_C = new p134_C(5);
	if (flag != 0) { defer (p) p134_add(9); }
	return p, 3;
}

fn p134_pair_two () : ptr p134_C, i64 {
	var p : ptr p134_C = new p134_C(5);
	defer (p) p134_add(1);
	defer (p) p134_add(2);
	return p, 7;
}

fn p134_rec (n : i64) : ptr p134_C {
	var p : ptr p134_C = new p134_C(n);
	if (n > 0) {
		var inner : ptr p134_C = p134_rec(n - 1);
		delete inner;
		defer (p) p134_add(9);
	}
	return p;
}

fn p134_case_pair (flag : i64) : i64 {
	p134_ev = 0;
	var q : ptr p134_C, n : i64 = p134_pair(flag);
	if (n != 3 || p134_ev != 0) return 1;
	var x : i64 = q.x;
	if (x != 5) return 2;
	delete q;
	if (p134_ev != (flag != 0 ? 95 : 5)) return 3;
	return 0;
}

fn p134_case_pair_two () : i64 {
	p134_ev = 0;
	var q : ptr p134_C, n : i64 = p134_pair_two();
	if (n != 7 || p134_ev != 0) return 1;
	var x : i64 = q.x;
	if (x != 5) return 2;
	delete q;
	if (p134_ev != 215) return 3;
	return 0;
}

fn p134_case_rec () : i64 {
	p134_ev = 0;
	var q : ptr p134_C = p134_rec(2);
	if (p134_ev != 91) return 1;
	var x : i64 = q.x;
	if (x != 2) return 2;
	delete q;
	if (p134_ev != 9192) return 3;
	return 0;
}

pub fn main () : i64 {
	if (p134_case_pair(1) != 0) return 1;
	if (p134_case_pair(0) != 0) return 2;
	if (p134_case_pair_two() != 0) return 3;
	if (p134_case_rec() != 0) return 4;
	return 0;
}
