import "core";
extern fn _exit (code : i32) : void;
var gi : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { _exit(self.x as i32); } }
type PC = ptr Caja;
var g : PC[] = new PC[2];
pub fn main () : i64 {
	var i : i64 = gi;
	g[i] = new Caja(5);
	g[i] = new Caja(7);
	return 0;
}
