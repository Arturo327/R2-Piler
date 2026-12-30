fn chain<T>(_x : T) : i64 {
    var p : ptr T = NULL;
    return chain(p);
}

pub fn main () : i64 { return chain(0); }
