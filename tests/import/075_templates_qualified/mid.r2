import "leaf";

pub fn sumpt<T: +>(a : T, b : T) : i64 {
    var p : leaf::Pt = leaf::mkpt((a + b) as i64, 7);
    return p.x + p.y;
}
