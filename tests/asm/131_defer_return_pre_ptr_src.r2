import "core";

var p131_ev : i64 = 0;

fn p131_add (v : i64) : void { p131_ev = p131_ev * 10 + v; }

class p131_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p131_ev = p131_ev * 10 + self.x; }
}

fn p131_make (flag : i64) : ptr p131_C {
	var p : ptr p131_C = new p131_C(5);
	if (flag != 0) { defer (p) p131_add(9); }
	return p;
}

fn p131_case_armed () : i64 {
	p131_ev = 0;
	var q : ptr p131_C = p131_make(1);
	if (p131_ev != 0) return 1;
	var x : i64 = q.x;
	if (x != 5 || p131_ev != 0) return 2;
	delete q;
	if (p131_ev != 95) return 3;
	return 0;
}

fn p131_case_unarmed () : i64 {
	p131_ev = 0;
	var q : ptr p131_C = p131_make(0);
	if (p131_ev != 0) return 1;
	var x : i64 = q.x;
	if (x != 5 || p131_ev != 0) return 2;
	delete q;
	if (p131_ev != 5) return 3;
	return 0;
}

fn p131_branch (flag : i64) : ptr p131_C {
	var p : ptr p131_C = new p131_C(5);
	if (flag != 0) { defer (p) p131_add(1); }
	else { defer (p) p131_add(2); }
	return p;
}

fn p131_case_branch () : i64 {
	p131_ev = 0;
	var q : ptr p131_C = p131_branch(1);
	var x : i64 = q.x;
	if (x != 5 || p131_ev != 0) return 1;
	delete q;
	if (p131_ev != 15) return 2;
	p131_ev = 0;
	var r : ptr p131_C = p131_branch(0);
	var y : i64 = r.x;
	if (y != 5 || p131_ev != 0) return 3;
	delete r;
	if (p131_ev != 25) return 4;
	return 0;
}

fn p131_make_free (flag : i64) : ptr i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = 7;
	if (flag != 0) { defer (p) { p131_ev = 9; core::free(p); } }
	return p;
}

fn p131_case_free () : i64 {
	p131_ev = 0;
	{
		var q : ptr i64 = p131_make_free(1);
		if (p131_ev != 0) return 1;
		var x : i64 = @q;
		if (x != 7) return 2;
	}
	if (p131_ev != 9) return 3;
	p131_ev = 0;
	{
		var r : ptr i64 = p131_make_free(0);
		if (p131_ev != 0) return 4;
		var y : i64 = @r;
		if (y != 7) return 5;
	}
	if (p131_ev != 0) return 6;
	return 0;
}

fn p131_make_delete (flag : i64) : ptr p131_C {
	var p : ptr p131_C = new p131_C(5);
	if (flag != 0) { defer (p) { p131_ev = p131_ev * 10 + 3; delete p; } }
	return p;
}

fn p131_case_delete_body () : i64 {
	p131_ev = 0;
	{
		var q : ptr p131_C = p131_make_delete(1);
		if (p131_ev != 0) return 1;
		var x : i64 = q.x;
		if (x != 5) return 2;
	}
	if (p131_ev != 35) return 3;
	p131_ev = 0;
	{
		var r : ptr p131_C = p131_make_delete(0);
		if (p131_ev != 0) return 4;
		var y : i64 = r.x;
		if (y != 5) return 5;
	}
	if (p131_ev != 5) return 6;
	return 0;
}

fn p131_case_multi () : i64 {
	p131_ev = 0;
	var a : ptr p131_C = p131_make(1);
	var b : ptr p131_C = p131_make(0);
	var c : ptr p131_C = p131_make(1);
	if (p131_ev != 0) return 1;
	delete a;
	if (p131_ev != 95) return 2;
	delete b;
	if (p131_ev != 955) return 3;
	delete c;
	if (p131_ev != 95595) return 4;
	return 0;
}

fn p131_branch_delete (flag : i64) : i64 {
	p131_ev = 0;
	var q : ptr p131_C = p131_make(1);
	if (flag != 0) p131_add(1);
	else p131_add(2);
	delete q;
	return p131_ev;
}

pub fn main () : i64 {
	if (p131_case_armed() != 0) return 1;
	if (p131_case_unarmed() != 0) return 2;
	if (p131_case_branch() != 0) return 3;
	if (p131_case_free() != 0) return 4;
	if (p131_case_delete_body() != 0) return 5;
	if (p131_case_multi() != 0) return 6;
	if (p131_branch_delete(1) != 195) return 7;
	if (p131_branch_delete(0) != 295) return 8;
	return 0;
}
