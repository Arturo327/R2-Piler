// A reference overload is chosen by the lvalue's referent type.
fn t (x : &i64) : i64 { return x; }
fn t (x : &i32) : i64 { return x as i64 + 10; }

pub fn main () : i64 {
	var a : i64 = 1;
	var b : i32 = 2;
	return t(a) * 10 + t(b);
}