// Overloaded functions and methods dispatch by exact type, arity and defaults.
fn pick (x : i64) : i64 { return x + 1; }
fn pick (x : i32) : i64 { return x as i64 + 2; }
fn pick (x : i64, y : i64 = 10) : i64 { return x + y; }

fn area (w : i64) : i64 { return w * w; }
fn area (w : i64, h : i64) : i64 { return w * h; }

fn get (_i : i64) : i64 { return 99; }

class Box {
	v : i64;
	init (self, v : i64) { self.v = v; }
	fn get (self) : i64 { return self.v; }
	fn get (self, d : i64) : i64 { return self.v + d; }
	fn make (v : i64) : i64 { return v; }
	fn make (v : i64, w : i64) : i64 { return v + w; }
	fn probe (self) : i64 { return get(self); }
}

pub fn main () : i64 {
	var b : Box = Box(2);
	return pick(1) + pick(1 as i32) + pick(1, 2)
			+ area(3) + area(3, 4)
			+ b.get() + b.get(5) + Box::make(1) + Box::make(1, 2)
			+ b.probe() + get(0);
}