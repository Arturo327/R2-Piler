from "stdlib" import malloc, free;

fn sum (rest : ...f64) : f64 {
	var s : f64 = 0.0;
	for (var i : rest) { s = s + rest[i]; }
	return s;
}

fn total (rest : ...any) : f64 {
	var s : f64 = 0.0;
	for (var i : rest) { s = s + (rest[i] as f64); }
	return s;
}

pub fn main() : i64 {
	var a : f64 = sum(1.5, 2.5, 3.0);
	var b : f64 = total(1.0, 2.0, 3.0);
	var p : ptr f32 = new f32[4];
	@(p + 2) = 4.5;
	var c : f32 = @(p + 2);
	delete p;
	return (a as i64) * 10 + (b as i64) + (c as i64);
}
