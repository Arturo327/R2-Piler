fn add<T: +>(a : T, b : T) : T { return a + b; }
struct P { x : i64; }
fn get<T>(p : ptr T) : T { return @p; }
pub fn main () : i64 {
    var p : P = { .x = 3 };
    return add<i32>(1, 2) as i64 + get($p).x;
}
