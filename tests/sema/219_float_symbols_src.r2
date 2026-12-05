var a : f32 = 1.5;
var b : f64 = 2;

fn f(x : f32, y : f64, p : ptr f32) : f64 {
	var c : f64 = x + y;
	var d : f32 = y as f32;
	var e : u64 = c as u64;
	var g : f32 = p[0];
	var h : any = d;
	return c + (e as f64) + (g as f64) + (h as f64);
}

pub fn main() : i64 { var w : f64 = f(a, b, $a); return w as i64; }
