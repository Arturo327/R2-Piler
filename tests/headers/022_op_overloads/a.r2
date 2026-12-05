module "hvo";

export class V {
	v : i64;

	init (self) { self.v = 1; }
	init (self, v : i64) { self.v = v; }

	op + (self, b : V) : V { return V(self.v + b.v); }
	op + (self, k : i64) : V { return V(self.v + k); }
}
