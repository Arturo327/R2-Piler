module "life";

var destroyed : i64 = 0;

pub class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { destroyed = destroyed + self.x; }
}

/* Returns an initialized class by value: the caller owns `drop`. */
pub fn make (v : i64) : C {
	return C(v);
}

pub fn peek (c : C) : i64 { return c.x; }

pub fn count () : i64 { return destroyed; }
