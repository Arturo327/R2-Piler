module "inh";

export class Base {
	a : i64;

	init (self, a : i64) { self.a = a; }

	virtual fn get (self) : i64 { return self.a; }

	fn twice (self) : i64 { return self.a * 2; }
}

export class Der(Base) {
	b : i64;

	init (self, a : i64, b : i64) {
		super(a);
		self.b = b;
	}

	fn get (self) : i64 { return super.get() + self.b; }

	fn sum (self) : i64 { return self.a + self.b; }
}

