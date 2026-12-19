import "core";
var d : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { d += self.x; } }
type PC = ptr Caja;
pub fn main () : i64 {
	var s : PC[] = new PC[2];
	s[0] = new Caja(5);
	s[1] = new Caja(7);
	var t : PC[] = s;
	var a : PC = t[0];
	var b : PC = t[1];
	return d + a.x + b.x;
}
