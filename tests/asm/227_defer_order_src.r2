var seq : i64 = 0;
var bad : i64 = 0;

fn mark (n : i64) : void {
    if (seq != n) bad = 1;
    seq = seq + 1;
}

fn f () : i64 {
    defer mark(2);
    defer mark(1);
    mark(0);
    return 0;
}

pub fn main () : i64 {
    f();
    return bad + (seq == 3 ? 0 : 2);
}
