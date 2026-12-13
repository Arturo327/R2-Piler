extern fn printf (fmt : ptr i8, ...) : i64;
extern fn malloc (n : u64) : own ptr void;

pub fn main () : i64 {
	var p : ptr i8 = malloc (4);
	p[0] = 65;
	p[1] = 0;
	var n : i64 = printf ("%s-%p", p, p);
	return n > 0 ? 0 : 9;
}
