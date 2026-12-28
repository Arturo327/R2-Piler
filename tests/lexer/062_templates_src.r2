fn add<T: +, *; U: class>(a : T, b : U) : T {
    return a + 1;
}
fn idx<T: []>(a : T, i : i64) : i64 {
    return a[i];
}
pub fn main () : i64 {
    return add<i32, i64>(1, 2) as i64;
}
