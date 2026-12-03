module "ovl";

pub fn f (x : i64) : i64 { return x; }
pub fn f (x : i32) : i64 { return x as i64; }

fn g (x : i64) : i64 { return x; }
fn g (x : i32) : i64 { return x as i64; }

fn h (x : i64) : i64 { return x; }

class C {
	x : i64;

	init (self) { self.x = 0; }

	fn m (self, v : i64) : i64 { return self.x + v; }
	fn m (self, v : i32) : i64 { return self.x + v as i64; }
	fn solo (self) : i64 { return self.x; }
}

pub fn caller (x : i64) : i64 {
	var c : C = C();
	return f(x) + f(x as i32) + g(x) + g(x as i32) + h(x)
			+ c.m(x) + c.m(x as i32) + c.solo();
}

pub fn main () : i64 { return caller(1); }