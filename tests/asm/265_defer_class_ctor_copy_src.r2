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
	defer (c) add(50 + c.x);
	var c2 : Persona = Persona(9);
	sink(c2.x);
	c2 = c;
	c = Persona(2);
	sink(c2.x);
	sink(c.x);
	return seen - 14112;
}
