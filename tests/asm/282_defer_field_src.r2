import "stdlib";

var seen : i64 = 0;

fn note (q : ptr i64) : void { if (q[0] == 77) seen += 1; }

struct S {
	p : ptr i64;
}

pub fn main () : i64 {
	var s : S;
	s.p = stdlib::malloc (8);
	if (s.p == NULL) return 9;
	s.p[0] = 77;
	defer (s.p) note (s.p);
	return seen == 1 ? 0 : 9;
}
