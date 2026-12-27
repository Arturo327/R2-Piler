var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

struct P { x : i64; y : i64; }

fn run_slice () : void {
    arr a : i32[2] = {4, 5};
    arr b : i32[1] = {6};
    var v : i32[] = a;
    defer (v) add((v.len + v[0]) as i64);
    v = b;
    sink(v[0] as i64);
}

fn run_struct () : void {
    var p : P = {.x = 1, .y = 2};
    defer (p) add(p.x + p.y);
    p = ({.x = 5, .y = 6} as P);
    sink(p.x);
}

pub fn main () : i64 {
    run_slice();
    var s1 : i64 = seen;
    run_struct();
    var s2 : i64 = seen;
    if (s1 != 6) return 1;
    if (s2 != 63) return 2;
    return 0;
}
