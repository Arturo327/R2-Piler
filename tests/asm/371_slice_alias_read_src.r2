import "core";
var d : i64 = 0;
class Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { d += self.x; } }
type PC = ptr Caja;
fn passthru (s : PC[]) : PC[] { return s; }
pub fn main () : i64 {
	var s : PC[] = new PC[2];
	s[0] = new Caja(5);
	s[1] = new Caja(7);
	var t : PC[] = passthru(s);
	var e0 : PC = t[0];
	var e1 : PC = t[1];
	return d + e0.x + e1.x;
}
