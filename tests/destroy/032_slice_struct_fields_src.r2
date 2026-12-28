import "core";

var p032_sum : i64 = 0;
var p032_cnt : i64 = 0;

class Inner {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { p032_sum += self.x; p032_cnt += 1; }
}

struct S {
	c : Inner;
}

pub fn main () : i64 {
	var total : i64 = 0;

	{
		var s : S[] = new S[2];
		s[0].c = Inner(1);
		s[1].c = Inner(2);
		total += s[0].c.x + s[1].c.x;
	}
	{
		arr a : S[2];
		a[0].c = Inner(3);
		a[1].c = Inner(4);
		total += a[0].c.x + a[1].c.x;
	}
	return total + p032_sum + p032_cnt;
}
