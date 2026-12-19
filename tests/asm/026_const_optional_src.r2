enum f132_E : i32 { A = 10, B = 20 }
struct f132_P { x : i64; y : i64; }
var f132_g : i64 = 7;

fn f132_sum (a : i64, b : i64 = 1, c : i64 = 2) : i64 {
	return a + b + c;
}

fn f132_pick (a : i64, b : i64 = 4) : i64 {
	return a * b;
}

fn f132_addr (p : ptr i64 = $f132_g) : i64 {
	return @p;
}

fn f132_st (p : f132_P = { .x = 2, .y = 3 } as f132_P) : i64 {
	return p.x + p.y;
}

fn f132_en (e : f132_E = f132_E.B) : i64 {
	return e as i64;
}

pub fn f132_main () : i64 {
	var r : i64 = 0;
	r += f132_sum(10);
	r += f132_sum(10, 20);
	r += f132_sum(10, c = 20);
	r += f132_sum(b = 5, a = 10);
	r += f132_pick(3);
	r += f132_pick(3, 5);
	r += f132_addr();
	r += f132_st();
	r += f132_en();
	return r;
}

struct f173_S { a : const i64; b : i64; }

var f173_g : const i64 = 40;
arr f173_ga : const i64[2] = {1, 2};

fn f173_add1(x : const i64) : i64 { return x + 1; }

fn f173_peek(p : ptr const i64) : i64 { return @p; }

pub fn f173_main() : i64 {
  var x : const i64 = f173_g;
  var total : i64 = x + f173_ga[1] + f173_add1(x) + f173_peek(f173_ga);
  arr local : i64[3] = {7, 8, 9};
  var v : const i64[] = local;
  var s : f173_S = {.a = 100, .b = 20};
  var cs : const f173_S = s;
  var p : ptr const i64 = $f173_g;
  total = total + v[2] + cs.a + cs.b + @p;
  return total;
}

type f174_CI = const i32;

struct f174_P { x : const i64; y : i64; }

fn f174_addc(x : const i32) : const i32 { return x + 1; }

fn f174_sum(s : f174_P) : i64 { return s.x + s.y; }

fn f174_pick(p : ptr const f174_P) : i64 { return p.x + p.y; }

pub fn f174_main() : i64 {
  var a : f174_CI = 10;
  var b : i32 = f174_addc(a);
  var p : f174_P = {.x = 20, .y = 30};
  var cp : const f174_P = p;
  var q : ptr const f174_P = $p;
  var alias : i64 = cp.x + cp.y + (b as i64) + f174_sum(cp);
  return alias + f174_pick(q);
}

pub fn main() : i64 {
	if ((f132_main() & 255) != 152) { return 1; }
	if ((f173_main() & 255) != 253) { return 2; }
	if ((f174_main() & 255) != 161) { return 3; }
	return 0;
}
