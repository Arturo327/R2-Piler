import "core";

extern fn _exit (code : i32) : void;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { _exit(self.x as i32); }
}

type PC = ptr Caja;

var s : PC[];

pub fn main () : i64 {
	s = new PC[1];
	s[0] = new Caja(7);
	return 0;
}
