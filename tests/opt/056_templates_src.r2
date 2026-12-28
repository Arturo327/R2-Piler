fn add<T: +>(a : T, b : T) : T { return a + b; }
pub fn main () : i64 {
    return add<i32>(20, 22) as i64;
}
