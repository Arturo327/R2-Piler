import C "lib.h" as libc;

pub fn total (p : ptr libc::Point) : i64 {
	return libc::sum_point(p) as i64;
}
