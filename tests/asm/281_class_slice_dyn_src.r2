import "stdlib";

var seen : i64 = 0;

class P {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { seen += self.x > 0 ? 1 : 1; }
}

pub fn main (argc : i64) : i64 {
	var s : P[] = new P[2];
	var k : i64 = argc - 1;

	if (k < 0) k = 0;
	s[k] = P(1);
	s[k + 1] = P(2);
	delete s;
	return seen == 2 ? 0 : 9;
}
