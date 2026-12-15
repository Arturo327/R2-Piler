extern fn malloc (n : u64) : own ptr void;
extern fn free (p : consume ptr void) : void;
var freed : i64 = 0;
fn rel (q : ptr i8) : void { freed += 1; free(q); }
fn borrowfn (_q : ptr i8) : void { freed += 100; }
pub fn main () : i64 {
	var cb : ptr fn (q : ptr i8) : void = rel;
	var slot : ptr (ptr fn (q : ptr i8) : void) = $cb;
	@slot = borrowfn;
	var p : ptr i8 = malloc(4);
	cb(p);
	return freed;
}
