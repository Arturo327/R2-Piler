import "core";

var p136_ev : i64 = 0;
var p136_cnt_p : i64 = 0;
var p136_ok : i64 = 0;

class p136_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) {
		if (self.x == 10 || self.x == 11) p136_cnt_p += 1;
		else if (self.x == 4) {
			if (p136_ok != 0) core::exit(42);
		}
		else p136_ev = p136_ev * 10 + self.x;
	}
}

struct p136_S {
	c : p136_C;
	p : ptr p136_C;
}

var p136_g : p136_S = {.c = p136_C(1), .p = new p136_C(10)};

pub fn main () : i64 {
	var i : i64 = 0;

	while (i < 3) {
		i++;
		p136_g.c = p136_C(i + 1);
	}
	if (p136_ev != 123) return 1;
	p136_g.p = new p136_C(11);
	p136_g.p = NULL;
	if (p136_cnt_p != 2) return 2;
	p136_ok = 1;
	return 0;
}
