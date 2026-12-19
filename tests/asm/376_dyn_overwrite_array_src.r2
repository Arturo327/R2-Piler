import "core";
var d : i64 = 0;
var gi : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { d += self.x; } }
type PC = ptr Caja;
pub fn main () : i64 {
	arr a : PC[2];
	var i : i64 = gi;
	a[i] = new Caja(5);
	a[i] = new Caja(7);
	return d;
}
