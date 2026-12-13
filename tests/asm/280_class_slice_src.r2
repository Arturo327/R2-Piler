import "stdlib";

var seen : i64 = 0;

class P {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { seen += self.x > 0 ? 1 : 1; }
}

pub fn main () : i64 {
	var s : P[] = new P[2];
	s[0] = P(1);
	s[1] = P(2);
	delete s;
	return seen == 2 ? 0 : 9;
}
