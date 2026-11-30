pub fn main () : i64 {
	var a : i64 = 1;
	if (a == 1) {
		var b : i64 = 2;
		a = a + b;
	}
	for (var i : i64 = 0; i < 2; i = i + 1) {
		var c : i64 = i;
		a = a + c;
	}
	return a;
}
