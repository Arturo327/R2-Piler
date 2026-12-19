import "core";
extern fn _exit (code : i32) : void;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { _exit(self.x as i32); } }
struct H { p : ptr Caja; q : i64; }
var h : H;
pub fn main () : i64 {
	h.p = new Caja(5);
	h.p = new Caja(7);
	return 0;
}
