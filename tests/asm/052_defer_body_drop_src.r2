import "core";

var f314_dc : i64 = 0;
class f314_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f314_dc += self.x; }
}
fn f314_sink (_v : i64) : void { }
pub fn f314_main () : i64 {
	var c : f314_C = f314_C(5);
	defer (c) drop c;
	c = f314_C(7);
	f314_sink(c.x);
	return f314_dc;
}

var f315_dc : i64 = 0;
class f315_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f315_dc += self.x; }
}
pub fn f315_main () : i64 {
	var p : ptr f315_C = new f315_C(5);
	defer (p) drop p;
	p = new f315_C(7);
	var v : i64 = p.x;
	return f315_dc + v * 0;
}

var f316_saved : ptr i64 = NULL;
fn f316_sink (_v : i64) : void { }
pub fn f316_main () : i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = 77;
	defer (p) f316_saved = p;
	f316_sink(@p);
	var v : i64 = @f316_saved;
	core::free(f316_saved);
	return v - 77;
}

pub fn main() : i64 {
	if ((f314_main() & 255) != 12) { return 1; }
	if ((f315_main() & 255) != 12) { return 2; }
	if ((f316_main() & 255) != 0) { return 3; }
	return 0;
}
