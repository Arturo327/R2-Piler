import "core";

extern fn _exit (code : i32) : void;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { _exit(self.x as i32); }
}

struct S { c : Caja; }

var g : S = {.c = Caja(5)};

pub fn main () : i64 {
	return 0;
}
