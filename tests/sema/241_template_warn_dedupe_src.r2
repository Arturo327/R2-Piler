fn f<T>(x : T) : i64 {
    var unused : i64 = 0;
    return x as i64;
}

pub fn main () : i64 {
    var a : i64 = f<i32>(1);
    var b : i64 = f<u32>(2);
    return a + b;
}
