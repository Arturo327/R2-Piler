import C "shared.h" as a;
import C "b.h" as b;

pub fn main () : i64 {
	var e : a::E = a::E.VAL_A;
	var p : a::Point = { .x = 4, .y = 5 };
	var st : a::Stream = NULL;
	var raw : ptr void = NULL;
	var ok : i32 = a::fa(e, $p, st) + b::fb(e, $p, st)
			+ a::fv(raw) + b::fb_void(raw);
	return ok == 4 ? 0 : 1;
}
