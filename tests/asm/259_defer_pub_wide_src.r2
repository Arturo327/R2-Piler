var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

arr g : i32[2] = {7, 8};
arr h : i32[1] = {9};

pub fn makes () : i32[] {
	var v : i32[] = g;
	defer (v) add((v.len + v[0]) as i64);
	return v;
}

pub struct P {
	x : i64;
	y : i64;
}

pub fn makep () : P {
	var p : P = {.x = 3, .y = 4};
	defer (p) add(p.x + p.y);
	return p;
}

pub fn main () : i64 {
	var w : i32[] = makes();
	if (seen != 0) return 90;
	var t : i64 = w[0] as i64;
	sink(t);
	w = h;
	if (seen != 9) return 91;
	var q : P = makep();
	if (seen != 9) return 92;
	var u : i64 = q.x + q.y;
	sink(u);
	q = ({.x = 0, .y = 0} as P);
	sink(q.x);
	return seen + t + u - 111;
}
