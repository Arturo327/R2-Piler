import C "a.h" as c1;

pub fn one (m : c1::Mode, s : ptr c1::Scale, h : c1::Handle) : i64 {
	return c1::c1fn(m, s, h) as i64;
}
