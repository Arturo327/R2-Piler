import C "mem.h";

pub fn main () : i64
{
	var p : ptr i64 = mem::malloc(8) as ptr i64;
	@p = 4;
	var q : ptr i64 = mem::malloc(8) as ptr i64;
	@q = 5;
	mem::free(q as ptr void);
	return mem::free_count();
}
