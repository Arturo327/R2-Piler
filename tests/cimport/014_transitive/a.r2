import "b";

export fn read (p : ptr thing::Thing) : i32 { return p.x; }

pub fn main () : i64 { return b::make() == NULL ? 0 : 1; }
