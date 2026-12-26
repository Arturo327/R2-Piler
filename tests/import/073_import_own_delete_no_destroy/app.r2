import "core";
import "lib";

pub fn main () : i64 {
	lib::zero();
	var p : ptr lib::B = lib::make();
	var a : i64 = p.x;
	if (a != 3 || lib::hits != 2) return 1;
	lib::zero();
	var q : ptr lib::B = lib::make();
	delete q;
	if (lib::hits != 2) return 2;
	lib::zero();
	var r : ptr lib::B = lib::make();
	drop r;
	if (lib::hits != 2) return 3;
	return 0;
}
