struct Hidden { x : i64; }
fn sumh (h : Hidden) : i64 { return h.x + 3; }
fn inner<T: +>(a : T, b : T) : T { return a + b; }

pub fn add<T: +>(a : T, b : T) : T { return inner<T>(a, b) + 1; }
pub fn pre () : i64 { return add<i64>(10, 20); }
pub fn hsum<T: +>(a : T) : i64 {
    var h : Hidden = { .x = (a + a) as i64 };
    return sumh(h);
}

pub class Box {
    v : i64;
    init<T: +>(self, x : T) { self.v = x as i64; }
    destroy (self) { self.v = 0; }
    priv fn bump (self, x : i64) : i64 { return self.v + x + 1; }
    fn calc<T: +>(self, x : T) : i64 {
        return self.bump(x as i64) + inner<T>(x, x) as i64;
    }
}
