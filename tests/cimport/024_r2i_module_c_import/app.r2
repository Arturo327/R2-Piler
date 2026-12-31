import "lib";

pub fn main () : i64 {
	var p : libc::Point = { .x = 3, .y = 4 };
	return lib::total($p) - 7;
}
