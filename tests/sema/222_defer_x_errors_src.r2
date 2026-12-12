var g : i64 = 0;

fn log (v : i64) : void {
	g = g * 10 + v;
}

pub fn main () : i64 {
	var n : i64 = 1;
	var m : i64 = 2;
	defer (n) log(m);
	defer (g) log(n);
	defer (n) n = 5;
	return g;
}
