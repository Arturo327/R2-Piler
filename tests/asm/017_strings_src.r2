pub fn f149_main() : i64 {
	var s : char[] = "Hello, world";
	var n : i64 = s.len;
	if (s[0] != 'H') return 1;
	if (s[11] != 'd') return 2;
	s = "hi";
	if (s.len != 2) return 4;
	var t : char[] = "abc";
	var p : char[] = s;
	return n + t.len + s.len + p.len;
}

struct f150_P { n : i64; name : char[]; }
var f150_g : char[] = "global";

fn f150_take(s : char[]) : i64 { return s.len; }
fn f150_give() : char[] { return "returned"; }

pub fn f150_main() : i64 {
	static var sg : char[] = "static!";
	var s : char[] = "Hello";
	var p : f150_P = {.n = 1, .name = "field"};
	var q : f150_P = {.n = 2, .name = s};
	var total : i64 = f150_take("arg") + f150_take(s) + f150_give().len;
	total += p.name.len + q.name.len;
	total += f150_g.len + sg.len + f150_g[0] as i64;
	if (p.name[0] != 'f') return 1;
	if (f150_give()[0] != 'r') return 2;
	if (sg[3] != 't') return 3;
	return total;
}

pub fn main() : i64 {
	if ((f149_main() & 255) != 19) { return 1; }
	if ((f150_main() & 255) != 142) { return 2; }
	return 0;
}
