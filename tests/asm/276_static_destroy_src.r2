import "stdlib";
class C {
	x : i64;
	init (self, v : i64) { self.x = v * 7; }
	destroy (self) { stdlib::exit(self.x as i32); }
}
fn f () : i64 {
	static var c : C = C(1);
	return c.x;
}
pub fn main () : i64 {
	f();
	return 0;
}
