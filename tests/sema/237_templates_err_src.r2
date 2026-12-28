pub fn need<T: +>(x : T) : T { return x + x; }
pub fn make<T: class, init>() : T { return T(1); }
class NC { x : i64; }
struct S { a : i64; }
pub fn main () : i64 {
    var s : S = { .a = 1 };
    var a : S = need(s);
    var b : i64 = make<i64>();
    var c : NC = make<NC>();
    var d : i64 = need<void>(0);
    return s.a + b + c.x + d;
}
