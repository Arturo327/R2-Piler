var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var a : C = C(1);
	var b : C = C(2);
	sink(b.x);
	b = a;
	sink(b.x);
	return b.x + dc * 10;
}
