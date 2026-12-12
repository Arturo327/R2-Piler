fn bad_del (p : own(delete) ptr i64) : void {
}

fn bad_scalar (p : own i64) : i64 {
	return p;
}

fn bad_pointee (pp : ptr own i64) : void {
}

fn bad_both () : own ptr own ptr i64 {
	return NULL;
}

pub fn main () : i64 {
	return bad_scalar(1);
}
