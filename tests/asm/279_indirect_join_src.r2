extern fn malloc (n : u64) : own ptr void;
extern fn free (p : consume ptr void) : void;

var freed : i64 = 0;

fn fw1 (q : ptr i8) : void { free (q); freed += 1; }
fn fw2 (q : ptr i8) : void { free (q); freed += 100; }

pub fn main (argc : i64) : i64 {
	var f : ptr fn (q : ptr i8) : void = fw1;
	var p : ptr i8 = malloc (4);

	if (argc > 1) f = fw2;
	f (p);
	return freed == 1 || freed == 100 ? 0 : 9;
}
