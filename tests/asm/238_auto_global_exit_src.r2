import "stdlib";
extern fn _exit (code : i32) : void;

pub class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { _exit(self.x as i32); }
}

pub var g : const ptr C = new C(9);

pub fn main () : i64 {
	stdlib::exit(3);
	return 0;
}
