fn mixed (a : i64, x : f64, b : i64, y : f64, c : i64, z : f64, d : i64, w : f64, e : i64, v : f64, g : i64, u : f64, h : i64, t : f64, i : i64, s : f64, j : i64, r : f64, k : i64, q : f64) : f64 {
	return (a + b + c + d + e + g + h + i + j + k) as f64 + x + y + z + w + v + u + t + s + r + q;
}

fn f32sum (a : f32, b : f32, c : f32, d : f32, e : f32, f : f32, g : f32, h : f32, i : f32, j : f32) : f32 {
	return a + b + c + d + e + f + g + h + i + j;
}

pub fn main() : i64 {
	var v : f64 = mixed(1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5, 8, 8.5, 9, 9.5, 10, 10.5);
	var w : f32 = f32sum(1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0);
	return v as i64 + w as i64;
}
