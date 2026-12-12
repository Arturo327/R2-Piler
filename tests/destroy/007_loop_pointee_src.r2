extern fn fill(pp : ptr own ptr i64) : void;

pub fn main() : i64 {
	var total : i64 = 0;
	var i : i64 = 0;
	while (i < 3) {
		var p : ptr i64 = NULL;
		fill($p);
		if (p != NULL) total += @p;
		i += 1;
	}
	return total;
}
