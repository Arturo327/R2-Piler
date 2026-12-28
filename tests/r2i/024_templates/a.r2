module "api";

fn helper (x : i64) : i64 { return x + 1; }

pub fn add<T: +>(a : T, b : T) : T { return a + b; }

pub fn inc<T: +>(a : T) : T { return helper(a as i64) as T; }

pub class Box {
    v : i64;
    init (self, x : i64) { self.v = x; }
    fn plus<T: +>(self, x : T) : T {
        if (self.v == 0) { return x; }
        return x + x;
    }
}
