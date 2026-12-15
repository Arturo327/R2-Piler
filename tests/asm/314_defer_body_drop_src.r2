var dc : i64 = 0;
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { dc += self.x; }
}
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var c : C = C(5);
	defer (c) drop c;
	c = C(7);
	sink(c.x);
	return dc;
}
