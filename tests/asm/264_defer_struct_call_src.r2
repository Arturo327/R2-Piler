var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

struct P {
	x : i64;
	y : i64;
}

fn make_p (v : i64) : P {
	return ({.x = v, .y = v + 1} as P);
}

pub fn main () : i64 {
	var p : P = {.x = 1, .y = 2};
	defer (p) add(p.x * 10 + p.y);
	p = make_p(5);
	var s : i64 = seen;
	sink(p.x);
	return s * 10 + p.x + p.y - 131;
}
