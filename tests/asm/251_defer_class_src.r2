var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

class Persona {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { add(self.x); }
}

pub fn main () : i64 {
	var c : Persona = Persona(1);
	defer (c) add(c.x + 10);
	c = Persona(2);
	var s : i64 = seen;
	sink(c.x);
	return s - 111;
}
