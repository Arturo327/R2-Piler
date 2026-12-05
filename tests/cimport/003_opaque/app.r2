import C "bits.h";

pub fn main () : i64
{
	var f : ptr bits::Flags = bits::make_flags(5);

	if (bits::read_flags(f) != 5) { return 1; }
	return 0;
}