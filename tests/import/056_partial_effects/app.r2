import "stdlib";
import "lib";

pub fn main () : i64 {
	var a : ptr i64 = stdlib::malloc(8) as ptr i64;
	var b : ptr i64 = stdlib::malloc(8) as ptr i64;

	lib::take(a as ptr void);
	lib::keep(b as ptr void);
	return @a + @b;
}
