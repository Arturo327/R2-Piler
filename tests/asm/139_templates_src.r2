fn add<T: +>(a : T, b : T) : T { return a + b; }
fn ctr<T>() : i64 {
    static var n : i64 = 0;
    n += 1;
    return n;
}
struct Pair { a : i64; b : i64; }
fn mk<T: +>(x : T) : Pair {
    return { .a = x as i64, .b = add(x, x) as i64 } as Pair;
}
class Box {
    v : i64;
    init<T: +>(self, x : T) { self.v = x as i64; }
    destroy (self) { self.v = 0; }
    fn plus<T: +>(self, y : T) : T { return (self.v as T) + y; }
    fn make<T: +>(y : T) : T { return y + y + 1; }
}
pub fn main () : i64 {
    var a : i32 = add<i32>(2, 3);
    var p : Pair = mk<i32>(4);
    var b : Box = Box<i32>(10);
    var c : i64 = b.plus<i32>(5) as i64;
    var d : i64 = Box::make<i64>(3);
    var e : i64 = ctr<i64>() * 10 + ctr<i64>();
    var f : i64 = ctr<i32>();
    return (a as i64 + p.a + p.b + c + d + e + f) & 255;
}
