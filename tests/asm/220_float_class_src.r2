class C {
	x : f64;
	y : f32;

	init (self, x : f64, y : f32) { self.x = x; self.y = y; }

	fn get (self) : f64 { return self.x + (self.y as f64); }
}

var gc : C = C(1.5, 0.5);

fn readc (p : ptr const f32) : f32 { return @p; }

pub fn main() : i64 {
	var c : C = C(2.5, 0.5);
	var v : f32 = 3.5;
	var r : f32 = readc($v);
	return (c.get() as i64) + (gc.get() as i64) + (r as i64);
}
