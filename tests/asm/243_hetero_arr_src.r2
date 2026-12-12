var g : i64 = 0;

class Persona {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { g += self.x; }
}

fn make () : i64 {
	arr ps : Persona[2] = {Persona(1), Persona(2)};
	return ps[0].x + ps[1].x;
}

pub fn main () : i64 {
	var s : i64 = make();
	return s + g - 6;
}
