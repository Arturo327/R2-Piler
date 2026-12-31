var hits : i64 = 0;

fn bump (q : ptr i64) : void { if (q == NULL) { } hits += 1; }

pub fn main () : i64 {
	arr a : i64[3] = {1, 2, 3};
	defer (a[1 + 1]) bump($a[2]);
	a[2] = 9;
	return hits;
}
