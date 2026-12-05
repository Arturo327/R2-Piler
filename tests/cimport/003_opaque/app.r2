import C "bits.h";

pub fn main () : i64
{
	var f : ptr Flags = make_flags(5);

	if (read_flags(f) != 5) { return 1; }
	return 0;
}