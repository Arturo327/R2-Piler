// Real xmm homes: self tail call, tail call to another fn and 10 float args.
fn sum (n : i64, acc : f64) : f64
{
	if (n == 0) { return acc; }
	return sum(n - 1, acc + 1.5);
}

fn dbl (x : f64) : f64 { return x * 2.0; }
fn wrap (x : f64) : f64 { return dbl(x + 1.0); }

fn many (a : f64, b : f64, c : f64, d : f64, e : f64, f : f64,
         g : f64, h : f64, i : f64, j : f64) : f64
{
	return a + b + c + d + e + f + g + h + i + j;
}

pub fn main () : i64 {
	var a : f64 = sum(3, 1.5);
	var b : f64 = wrap(2.0);
	var c : f64 = many(1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0);

	if (a != 6.0) { return 1; }
	if (b != 6.0) { return 2; }
	if (c != 55.0) { return 3; }
	return 0;
}
