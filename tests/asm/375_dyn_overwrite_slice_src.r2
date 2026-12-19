import "core";
var d : i64 = 0;
var gi : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { d += self.x; } }
type PC = ptr Caja;
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var s : PC[] = new PC[2];
	var i : i64 = gi;
	s[i] = new Caja(5);
	sink(0);
	s[i] = new Caja(7);
	return d;
}
