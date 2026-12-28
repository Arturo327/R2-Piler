import "core";

var p137_sum : i64 = 0;
var p137_cnt : i64 = 0;
var p137_bodies : i64 = 0;
var p137_heap_cnt : i64 = 0;

class p137_Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p137_sum += self.x; p137_cnt += 1; }
}

class p137_B1 {
	a : p137_Inner;
	init (self) { self.a = p137_Inner(1); }
	destroy () { p137_bodies = p137_bodies * 10 + 8; }
}

class p137_D1(p137_B1) {
	b : p137_Inner;
	init (self) { super(); self.b = p137_Inner(2); }
	destroy () { p137_bodies = p137_bodies * 10 + 9; }
}

class p137_B2 {
	a : p137_Inner;
	init (self) { self.a = p137_Inner(1); }
	destroy () { p137_bodies = p137_bodies * 10 + 8; }
}

class p137_D2(p137_B2) {
	b : p137_Inner;
	init (self) { super(); self.b = p137_Inner(2); }
}

class p137_B3 {
	a : p137_Inner;
	init (self) { self.a = p137_Inner(1); }
}

class p137_D3(p137_B3) {
	b : p137_Inner;
	init (self) { super(); self.b = p137_Inner(2); }
	destroy () { p137_bodies = p137_bodies * 10 + 9; }
}

class p137_Outer {
	a : p137_Inner;
	b : p137_Inner;
	init (self) { self.a = p137_Inner(1); self.b = p137_Inner(2); }
	destroy () { p137_bodies = p137_bodies * 10 + 9; }
}

class p137_InnerHeap {
	p : ptr i64;
	init (self, v : i64) {
		self.p = core::malloc(8) as ptr i64;
		@self.p = v;
	}
	destroy (self) {
		p137_heap_cnt += 1;
		core::free(self.p as ptr void);
	}
}

class p137_OuterHeap {
	a : p137_InnerHeap;
	b : p137_InnerHeap;
	init (self) { self.a = p137_InnerHeap(1); self.b = p137_InnerHeap(2); }
	destroy (self) { self.a.p = self.a.p; }
}

fn p137_reset () : void {
	p137_sum = 0;
	p137_cnt = 0;
	p137_bodies = 0;
}

fn p137_both_auto_helper () : i64 {
	var d : p137_D1 = p137_D1();
	return d.a.x + d.b.x;
}

fn p137_outer_auto_helper () : i64 {
	var o : p137_Outer = p137_Outer();
	return o.a.x + o.b.x;
}

fn p137_check_both_drop () : i64 {
	p137_reset();
	var d : p137_D1 = p137_D1();
	var x : i64 = d.a.x + d.b.x;
	drop d;
	return (x == 3 && p137_sum == 3 && p137_cnt == 2 && p137_bodies == 98) ? 0 : 1;
}

fn p137_check_both_auto () : i64 {
	p137_reset();
	var x : i64 = p137_both_auto_helper();
	return (x == 3 && p137_sum == 3 && p137_cnt == 2 && p137_bodies == 98) ? 0 : 1;
}

fn p137_check_base_only () : i64 {
	p137_reset();
	var d : p137_D2 = p137_D2();
	var x : i64 = d.a.x + d.b.x;
	drop d;
	return (x == 3 && p137_sum == 3 && p137_cnt == 2 && p137_bodies == 8) ? 0 : 1;
}

fn p137_check_der_only () : i64 {
	p137_reset();
	var d : p137_D3 = p137_D3();
	var x : i64 = d.a.x + d.b.x;
	drop d;
	return (x == 3 && p137_sum == 3 && p137_cnt == 2 && p137_bodies == 9) ? 0 : 1;
}

fn p137_check_outer_drop () : i64 {
	p137_reset();
	var o : p137_Outer = p137_Outer();
	var x : i64 = o.a.x + o.b.x;
	drop o;
	return (x == 3 && p137_sum == 3 && p137_cnt == 2 && p137_bodies == 9) ? 0 : 1;
}

fn p137_check_outer_auto () : i64 {
	p137_reset();
	var x : i64 = p137_outer_auto_helper();
	return (x == 3 && p137_sum == 3 && p137_cnt == 2 && p137_bodies == 9) ? 0 : 1;
}

fn p137_check_heap () : i64 {
	p137_heap_cnt = 0;
	var o : p137_OuterHeap = p137_OuterHeap();
	var x : i64 = o.a.p[0] + o.b.p[0];
	drop o;
	return (x == 3 && p137_heap_cnt == 2) ? 0 : 1;
}

pub fn main () : i64 {
	if (p137_check_both_drop() != 0) return 1;
	if (p137_check_both_auto() != 0) return 2;
	if (p137_check_base_only() != 0) return 3;
	if (p137_check_der_only() != 0) return 4;
	if (p137_check_outer_drop() != 0) return 5;
	if (p137_check_outer_auto() != 0) return 6;
	if (p137_check_heap() != 0) return 7;
	return 0;
}
