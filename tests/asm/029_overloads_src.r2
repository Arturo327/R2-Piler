
// An overloaded name used as f211_a value is resolved by the expected ptr fn type.
fn f211_a (_x : i64) : i64 { return 1; }
fn f211_a (_x : i32) : i64 { return 2; }
fn f211_take (cb : ptr fn(i32) : i64) : i64 { return cb(0); }
fn f211_give () : ptr fn(i64) : i64 { return f211_a; }

type f211_Op = ptr fn(i32) : i64;
var f211_gcb : ptr fn(i64) : i64 = f211_a;

pub fn f211_main () : i64 {
	var zero : i64 = 0;
	var cb : ptr fn(i64) : i64;
	var cb2 : ptr fn(i32) : i64 = f211_a;
	var cbt : ptr fn(i32) : i64 = zero == 0 ? f211_a : f211_a;
	var cba : f211_Op = f211_a;
	cb = f211_a;
	var r : i64 = cb(0) * 10 + cb2(0);
	return r + f211_take(f211_a) + f211_give()(0) + f211_gcb(0) + cbt(0) + cba(0);
}

// A reference overload is chosen by the lvalue's referent type.
fn f212_t (x : &i64) : i64 { return x; }
fn f212_t (x : &i32) : i64 { return x as i64 + 10; }

pub fn f212_main () : i64 {
	var a : i64 = 1;
	var b : i32 = 2;
	return f212_t(a) * 10 + f212_t(b);
}

pub fn main() : i64 {
	if ((f211_main() & 255) != 20) { return 1; }
	if ((f212_main() & 255) != 22) { return 2; }
	return 0;
}
