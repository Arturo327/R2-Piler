pub fn pick (x : f32) : i64 { return 1 + (x as i64); }
pub fn pick (x : u64) : i64 { return 2 + (x as i64); }
pub fn pick (x : f64) : i64 { return 3 + (x as i64); }

pub fn other (x : f64) : i64 { return 10 + (x as i64); }
pub fn other (x : i32) : i64 { return 20 + x; }

pub fn main() : i64 {
	return pick(1.5) + other(1);
}
