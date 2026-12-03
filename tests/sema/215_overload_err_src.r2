// Overload diagnostics: ambiguous call, no matching overload, duplicate signature.
fn amb (x : i32) : i64 { return x as i64; }
fn amb (x : u32) : i64 { return x as i64; }
fn nope (x : i64) : i64 { return x; }
fn nope (x : ptr i64) : i64 { return 0; }
fn dup (x : i64) : i64 { return x; }
fn dup (x : i64) : i64 { return x + 1; }

pub fn main () : i64 {
	var s : ptr i8 = "x";
	var bad = amb;
	return amb(1) + nope(s);
}