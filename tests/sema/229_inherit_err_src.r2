class S {
	x : i64;
}

class Loop(Loop) {
	x : i64;
}

class BadBase(S) {
	x : i64;
}

class Animal {
	a : i64;
	init (self, a : i64) { self.a = a; }
	virtual fn sound (self) : i64 { return self.a; }
}

class Dog(Animal) {
	a : i64;
	priv virtual fn hidden (self) : i64 { return 1; }
	virtual fn yes (x : i64) : i64 { return x; }
	fn sound (self) : i64 { return 2; }
}

class Pup(Dog) {
	b : i64;
	init (self, b : i64) { self.b = b; }
}

struct St {
	s : i64;
}

class Wrong(St) {
	x : i64;
}

pub fn main () : i64 {
	return 0;
}
