import "core";

extern fn _exit (code : i32) : void;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { _exit(self.x as i32); }
}

struct H { c : ptr Caja; }

var h : H;

pub fn main () : i64 {
	h.c = new Caja(5);
	return 0;
}
