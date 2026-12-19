class Animal {
	name : i64;
	virtual fn speak (self) : i64 { return self.name; }
}

class Dog(Animal) {
	breed : i64;
	init (self, name : i64, breed : i64) {
		super(name);
		self.breed = breed;
	}
	fn speak (self) : i64 { return super.speak() + self.breed; }
	fn get (self) : i64 { return super.name; }
}

pub fn main () : i64 {
	var d : Dog = Dog(1, 2);
	return d.speak() + d.get();
}
