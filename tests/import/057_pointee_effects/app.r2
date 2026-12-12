import "stdlib";
import "lib";

pub fn main () : i64 {
	var p : ptr i64 = stdlib::malloc(8) as ptr i64;
	lib::drop_inner($p);
	var s : ptr ptr i64 = lib::get_slot();
	var v : i64 = @@s;
	var q : ptr i64 = NULL;
	lib::fill($q);
	return v + @q;
}
