var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { add(self.x); }
}
struct S { f : C; }
fn sink (_v : i64) : void { }
pub fn main () : i64 {
	var c : C = C(5);
	var s : S = {.f = c};
	c = C(7);
	sink(s.f.x);
	sink(c.x);
	return seen;
}
