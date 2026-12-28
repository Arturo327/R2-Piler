fn id<T>(x : T) : T { return x; }
fn plus<T: +, *>(a : T, b : T) : T { return a * b + a; }
fn plus(x : i64) : i64 { return x + 100; }
class C {
    v : i64;
    init<T: +>(self, x : T) { self.v = x as i64; }
    fn add<T: +>(self, y : T) : T { if (self.v == 0) { return y; } return y + y; }
}
pub fn main () : i64 {
    var a : i32 = plus<i32>(2, 3);
    var b : i64 = plus<i32>(2, 3) as i64;
    var c : i64 = plus(1);
    var d : C = C<i32>(4);
    var e : i64 = d.add(5);
    var f : i64 = id(7);
    return a as i64 + b + c + d.v + e + f;
}
