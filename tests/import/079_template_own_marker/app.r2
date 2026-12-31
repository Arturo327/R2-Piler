import "lib";

pub fn main () : i64 {
	var p : ptr lib::C = new lib::C(1);
	var h : i64 = lib::tf<lib::C>(p);
	return h == 1 ? 0 : 1;
}
