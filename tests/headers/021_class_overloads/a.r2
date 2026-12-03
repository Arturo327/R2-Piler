module "hovl";

export class C {
	x : i64;

	init (self) { self.x = 0; }

	fn get (self) : i64 { return self.x; }
	fn get (self, d : i64) : i64 { return self.x + d; }
}