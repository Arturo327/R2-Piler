extern fn touch (p : ptr i64) : void;

pub fn f (p : ptr i64, i : i64) : i64 {
	var x : i64 = p[i] + p[i];
	var y : i64 = p[i + 1];
	var z : i64 = p[i] + p[i];
	touch(p);
	var w : i64 = p[i] + p[i];
	p[0] = 9;
	var v : i64 = p[i] + p[i];
	return x + y + z + w + v;
}

pub fn main() : i64 {
	return 0;
}
