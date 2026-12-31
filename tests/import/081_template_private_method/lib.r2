pub class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	priv fn helper<T> (self, v : T) : i64 { return self.x + (v as i64); }
	fn pubm<T> (self, v : T) : i64 { return self.helper<T>(v); }
}
