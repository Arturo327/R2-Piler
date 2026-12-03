module "ovl";

pub fn kind (_x : i64) : i64 { return 1; }
pub fn kind (_x : i32) : i64 { return 2; }

pub class Box {
	v : i64;

	init (self, v : i64) { self.v = v; }

	fn get (self) : i64 { return self.v; }
	fn get (self, d : i64) : i64 { return self.v + d; }
}