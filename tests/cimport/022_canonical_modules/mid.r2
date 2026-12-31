import "lib1";
import "lib2";

export fn both (m : c1::Mode, s : ptr c1::Scale, h : c1::Handle) : i64 {
	return lib1::one(m, s, h) + lib2::two(m, s, h);
}
