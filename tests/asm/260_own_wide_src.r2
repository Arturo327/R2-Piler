var seen : i64 = 0;
fn add (v : i64) : void { seen = seen * 10 + v; }
fn sink (_v : i64) : void { }

pub fn rels (v : i32[]) : void { add(v.len as i64); }

pub struct P {
	x : i64;
	y : i64;
}
pub fn relp (p : P) : void { add(p.x + p.y); }

arr g : i32[2] = {7, 8};
arr h : i32[1] = {9};

pub fn makes () : own(rels) i32[] {
	return g;
}

pub fn makep () : own(relp) P {
	return ({.x = 3, .y = 4} as P);
}

pub fn main () : i64 {
	var w : i32[] = makes();
	var t : i64 = w[0] as i64;
	sink(t);
	w = h;
	if (seen != 2) return 91;
	var q : P = makep();
	var u : i64 = q.x + q.y;
	sink(u);
	q = ({.x = 0, .y = 0} as P);
	sink(q.x);
	return seen + t + u - 41;
}
