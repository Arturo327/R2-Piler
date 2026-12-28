import "lib";

pub fn main () : i64 {
    var a : i32 = lib::add<i32>(2, 3);
    var b : i64 = lib::add(10, 20);
    var c : i64 = lib::hsum<i32>(4);
    var box : lib::Box = lib::Box<i32>(5);
    var d : i64 = box.calc<i32>(2);
    var e : i64 = lib::pre();
    return a as i64 + b + c + d + e;
}
