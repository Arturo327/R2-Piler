var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

struct P {
	x : i64;
	y : i64;
}

pub fn main () : i64 {
	arr a : i32[2] = {4, 5};
	arr b : i32[1] = {6};
	var v : i32[] = a;
	defer (v) add(v[0] as i64);
	v = b;
	var p : P = {.x = 1, .y = 2};
	defer (p) add(p.x);
	p = ({.x = 3, .y = 4} as P);
	sink(v[0] + p.x);
	return seen;
}
