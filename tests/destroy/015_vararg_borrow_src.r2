extern fn malloc (n : u64) : own ptr void;
extern fn logf (fmt : ptr i8, ...) : void;

pub fn main () : i64 {
	var p : ptr i8 = malloc (4);
	logf ("%s", p);
	return 0;
}
