import "stdlib";
extern fn write (fd : i64, buf : ptr u8, n : u64) : i64;
arr buf1 : u8[1] = {68};
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { write(1, buf1, 1); }
}
var _c : C = C(1);
pub fn main () : i64 {
	stdlib::exit(3);
	return 0;
}
