module "inh";

pub class Animal {
	name : i64;

	init (self, name : i64) { self.name = name; }

	virtual fn speak (self) : i64 { return self.name; }

	destroy (self) { self.name = self.name; }
}

pub class Dog(Animal) {
	breed : i64;

	init (self, name : i64, breed : i64) {
		super(name);
		self.breed = breed;
	}

	fn speak (self) : i64 { return super.speak() + self.breed; }
}
