fn add<T: +; U: class>(a : T, b : U) : T {
    return a + 1;
}
class C {
    x : i64;
    init<T: +>(self, v : T) { self.x = v as i64; }
    fn m<T: init>(self, v : T) : T { return v; }
}
pub fn main () : i64 {
    var f : ptr fn(i64) : i64 = add<i64, i64>;
    var c : C = C<i32>(3);
    return f(1) + C::m<i64>(c, 2);
}
