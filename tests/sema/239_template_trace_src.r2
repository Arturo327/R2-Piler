fn a<T>(_x : T) : T { return b(_x); }
fn b<T>(_x : T) : T { return c<T>(_x); }
fn c<T>(_x : T) : T { return _x.nope; }
pub fn main () : i64 { return a<i32>(1); }
