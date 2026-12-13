extern fn malloc (n : u64) : own ptr void;
extern fn stash (p : ptr void) : void;

pub fn main () : i64 {
	var p : ptr i8 = malloc (4);
	stash (p as ptr void);
	return 0;
}
