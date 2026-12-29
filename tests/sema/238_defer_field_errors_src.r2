class C {
	x : i64;
	init (self, v : i64) { self.x = v; }
}

fn bump (v : i64) : void { if (v == 0) { } }

pub fn main () : i64 {
	var c : C = C(1);
	defer (c) c.x = 2;
	defer (c) c.x += 1;
	defer (c) c.x++;
	defer (c) bump(c.x);
	return 0;
}
