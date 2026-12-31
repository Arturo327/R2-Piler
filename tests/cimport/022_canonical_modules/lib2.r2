import C "b.h" as c2;

pub fn two (m : c2::Mode, s : ptr c2::Scale, h : c2::Handle) : i64 {
	return c2::c2fn(m, s, h) as i64;
}
