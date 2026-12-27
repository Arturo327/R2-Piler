import "core";
from "core" import malloc, free;

var dc : i64 = 0;

class Inner {
    x : i64;
    init (self, v : i64) { self.x = v; }
    destroy () { dc += 1; }
}

class Outer {
    p : ptr Inner;
    init (self) { self.p = new Inner(5); }
    destroy (self) { self.cleanup(); }
    fn cleanup (self) : void { self.cleanup2(); }
    fn cleanup2 (self) : void { delete self.p; }
}

pub fn main () : i64 {
    {
        var o : Outer = Outer();
        if (o.p.x != 5) return 90;
    }
    if (dc != 1) return 1;
    return 0;
}
