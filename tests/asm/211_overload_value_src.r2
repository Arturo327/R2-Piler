// An overloaded name used as a value is resolved by the expected ptr fn type.
fn a (_x : i64) : i64 { return 1; }
fn a (_x : i32) : i64 { return 2; }
fn take (cb : ptr fn(i32) : i64) : i64 { return cb(0); }
fn give () : ptr fn(i64) : i64 { return a; }

type Op = ptr fn(i32) : i64;
var gcb : ptr fn(i64) : i64 = a;

pub fn main () : i64 {
	var zero : i64 = 0;
	var cb : ptr fn(i64) : i64;
	var cb2 : ptr fn(i32) : i64 = a;
	var cbt : ptr fn(i32) : i64 = zero == 0 ? a : a;
	var cba : Op = a;
	cb = a;
	var r : i64 = cb(0) * 10 + cb2(0);
	return r + take(a) + give()(0) + gcb(0) + cbt(0) + cba(0);
}