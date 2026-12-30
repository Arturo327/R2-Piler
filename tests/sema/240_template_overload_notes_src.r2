struct S { a : i64; }

pub fn take (x : i64) : i64 { return x; }
pub fn take<T: +>(x : T, y : T) : T { return x + y; }
pub fn make (x : i64) : i64 { return x; }
pub fn make<T>() : T { var x : T; return x; }

class C {
    v : i64;
    init (self, x : i64) { self.v = x; }
    init<T: +>(self, x : T, y : T) { self.v = x as i64; }
    fn m (self, x : i64) : i64 { return x + self.v; }
    fn m<T: +>(self, x : T, y : T) : T { return x + y; }
}

pub fn main () : i64 {
    var s : S = { .a = 1 };
    var c : C = C(1);
    var _a : i64 = take(1.5);
    var _b : i64 = take(s, s);
    var _d : i64 = make();
    var _e : i64 = c.m(1.5);
    var _f : C = C(1.5);
    return c.v;
}
