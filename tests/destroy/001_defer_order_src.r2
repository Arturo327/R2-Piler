fn bye () : void { }

fn f (x : i64) : i64 {
    defer bye();
    if (x > 0) {
        defer bye();
        return 1;
    }
    return 0;
}

defer bye();
defer bye();

pub fn main () : i64 {
    return f(1);
}
