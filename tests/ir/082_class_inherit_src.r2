class Animal {
	name : i64;
	init (self, name : i64) { self.name = name; }
	virtual fn speak (self) : i64 { return self.name; }
}

class Dog(Animal) {
	breed : i64;
	init (self, name : i64, breed : i64) {
		super(name);
		self.breed = breed;
	}
	fn speak (self) : i64 { return super.speak() + self.breed; }
}

pub fn main () : i64 {
	var d : Dog = Dog(3, 4);
	var p : ptr Animal = $d;
	return p.speak() + d.speak();
}
