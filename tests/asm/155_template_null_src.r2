fn id<T> (x : T) : T { return x; }

pub fn main () : i64 {
	var p : ptr i64 = id(NULL);
	return p == NULL ? 0 : 1;
}
