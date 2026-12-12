from "stdlib" import malloc;

extern fn fill (pp : ptr own ptr i64) : void;
extern fn drop_inner (pp : ptr consume ptr i64) : void;
extern fn clear (r : &consume ptr i64) : void;
extern fn get_slot () : ptr own ptr i64;

pub fn main () : i64 {
	var a : ptr i64 = malloc(8);
	@a = 1;
	drop_inner($a);
	var b : ptr i64 = malloc(8);
	clear(b);
	var c : ptr i64 = NULL;
	fill($c);
	var v : i64 = @c;
	var s : ptr ptr i64 = get_slot();
	var w : i64 = @@s;
	return v + w;
}
