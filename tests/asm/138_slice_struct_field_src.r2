import "core";

var p138_sum : i64 = 0;
var p138_cnt : i64 = 0;
var p138_heap_cnt : i64 = 0;

class p138_Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p138_sum += self.x; p138_cnt += 1; }
}

struct p138_S {
	c : p138_Inner;
}

class p138_InnerHeap {
	p : ptr i64;
	init (self, v : i64) {
		self.p = core::malloc(8) as ptr i64;
		@self.p = v;
	}
	fn get (self) : i64 { return @self.p; }
	destroy (self) {
		p138_heap_cnt += 1;
		core::free(self.p as ptr void);
	}
}

struct p138_SH {
	c : p138_InnerHeap;
}

fn p138_run_slice () : i64 {
	p138_sum = 0;
	p138_cnt = 0;
	var ok : i64 = 0;

	{
		var s : p138_S[] = new p138_S[2];

		s[0].c = p138_Inner(1);
		s[1].c = p138_Inner(2);
		var mid_sum : i64 = p138_sum;
		var mid_cnt : i64 = p138_cnt;
		var a : i64 = s[0].c.x;
		var b : i64 = s[1].c.x;

		ok = (mid_sum == 0 && mid_cnt == 0 && a == 1 && b == 2);
	}
	return (ok != 0 && p138_sum == 3 && p138_cnt == 2) ? 0 : 1;
}

fn p138_run_fixed () : i64 {
	p138_sum = 0;
	p138_cnt = 0;
	var ok : i64 = 0;

	{
		arr a : p138_S[2];

		a[0].c = p138_Inner(1);
		a[1].c = p138_Inner(2);
		var mid_sum : i64 = p138_sum;
		var mid_cnt : i64 = p138_cnt;
		var x : i64 = a[0].c.x;
		var y : i64 = a[1].c.x;

		ok = (mid_sum == 0 && mid_cnt == 0 && x == 1 && y == 2);
	}
	return (ok != 0 && p138_sum == 3 && p138_cnt == 2) ? 0 : 1;
}

fn p138_run_uaf () : i64 {
	p138_heap_cnt = 0;
	var ok : i64 = 0;

	{
		var s : p138_SH[] = new p138_SH[2];

		s[0].c = p138_InnerHeap(5);
		s[1].c = p138_InnerHeap(6);
		var x : i64 = s[0].c.get();
		var y : i64 = s[1].c.get();

		ok = (x == 5 && y == 6);
	}
	return (ok != 0 && p138_heap_cnt == 2) ? 0 : 1;
}

pub fn main () : i64 {
	if (p138_run_slice() != 0) return 1;
	if (p138_run_fixed() != 0) return 2;
	if (p138_run_uaf() != 0) return 3;
	return 0;
}
