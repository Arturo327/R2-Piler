var ev : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { self.x = self.x; ev = ev * 10 + self.x; }
}

fn make (flag : i64) : C { return flag != 0 ? C(7) : C(3); }
fn varinit (flag : i64) : i64 {
	var c : C = flag != 0 ? C(7) : C(3);
	return c.x;
}
fn get (c : C) : i64 { return c.x; }
fn asarg (flag : i64) : i64 { return get(flag != 0 ? C(7) : C(3)); }

pub fn main () : i64 {
	var a : C = make(0);
	if (a.x != 3 || ev != 3) return 1;
	ev = 0;
	var b : C = make(1);
	if (b.x != 7 || ev != 7) return 2;
	ev = 0;
	if (varinit(0) != 3 || ev != 3) return 3;
	ev = 0;
	if (varinit(1) != 7 || ev != 7) return 4;
	ev = 0;
	if (asarg(0) != 3 || ev != 3) return 5;
	ev = 0;
	if (asarg(1) != 7 || ev != 7) return 6;
	return 0;
}
