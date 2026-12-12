var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

pub fn main () : i64 {
	arr a : i32[3] = {1, 2, 3};
	arr b : i32[2] = {4, 5};
	var v : i32[] = a;
	defer (v) add((v.len + v[0]) as i64);
	v = b;
	var s : i64 = seen;
	sink(v[0]);
	return s - 4;
}
