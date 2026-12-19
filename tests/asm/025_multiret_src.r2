import "core";
from "core" import malloc, free;

fn f118_split(a : i64) : i64, u32 {
    return a / 2, (a * 3) as u32;
}

pub fn f118_main() : i64 {
    var a : i64;
    var b : u32;
    a, b = f118_split(9);
    var c : i64, d : u32 = f118_split(7);
    var e : i64 = f118_split(5);
    var f : i64 = f118_split(f118_split(40));
    var g : i64 = f118_split(20) + 1;
    f118_split(100);
    return a + (b as i64) + c + (d as i64) + e + f + g;
}

arr f119_g : i64[4] = {10, 20, 30, 40};
arr f119_m : i64[3][2] = {{1, 2}, {3, 4}, {5, 6}};

fn f119_pick(x : i64[]) : i64[] {
    return x;
}

fn f119_whole() : i64[] {
    return f119_g;
}

fn f119_level() : i64[4] {
    return f119_g;
}

pub fn f119_main() : i64 {
    var s : i64[] = f119_pick(f119_g);
    var t : i64[] = f119_pick(f119_m[1]);
    var n : i64 = f119_pick(f119_g).len;
    var e : i64 = f119_pick(f119_g)[1];
    var u : i64[] = f119_whole();
    var s2 : i64[] = f119_level();
    var v : i64 = f119_level()[2];
    return s[0] + t.len + n + e + u.len + s2[1] + v;
}

arr f120_g : i64[3] = {7, 8, 9};
arr f120_m : i64[2][3] = {{1, 2, 3}, {4, 5, 6}};

fn f120_shape() : i64[3] {
    return f120_g;
}

fn f120_row(i : i64) : i64[3] {
    return f120_m[i];
}

fn f120_len_of(x : i64[3]) : i64 {
    return x[0] + x[2];
}

pub fn f120_main() : i64 {
    var s : i64[] = f120_shape();
    var t : i64[] = f120_row(1);
    var u : ptr i64 = f120_row(0);
    return s[1] + t.len + u[2] + f120_len_of(f120_shape()) + s.len;
}

struct f121_S { a : i64; b : u32; }
struct f121_P { x : i64; y : i64; }

arr f121_g : i64[4] = {1, 2, 3, 4};

fn f121_two(v : i64) : i64, u32 {
    return v + 1, (v + 2) as u32;
}

fn f121_q(v : i64) : f121_P, i64[] {
    var p : f121_P;
    p.x = v;
    p.y = v * 2;
    return p, f121_g;
}

pub fn f121_main() : i64 {
    var s : f121_S;
    arr v : i64[4];
    s.a, s.b = f121_two(10);
    v[0], v[1] = f121_two(20);
    f121_g[2], f121_g[3] = f121_two(30);
    var pp : ptr i64 = v;
    @pp, v[1] = f121_two(40);

    var a : f121_P;
    var sl : i64[];
    a, sl = f121_q(5);
    return s.a + (s.b as i64) + v[1] + f121_g[3] + a.x + a.y + sl[3];
}

struct f122_P { x : i64; y : i64; }
struct f122_Q { p : f122_P; z : i64; }

fn f122_mk(v : i64) : f122_P, i64 {
    var p : f122_P;
    p.x = v;
    p.y = v + 1;
    return p, v * 2;
}

fn f122_take(p : f122_P) : i64 {
    return p.x + p.y;
}

pub fn f122_main() : i64 {
    var a : f122_P = f122_mk(5);          // only the first value; buffer is bigger than f122_P
    var q : f122_Q;
    q.p = f122_mk(7);                // struct assignment from a multi call
    var c : i64 = f122_take(f122_mk(9));  // by-value argument from a multi call
    return a.x + a.y + q.p.x + q.p.y + c;
}

struct f123_Big { a : i64; b : i64; c : i64; d : i64; e : i64; f : i64; g : i64; h : i64; i : i64; }

fn f123_make (k : i64) : f123_Big
{
	var r : f123_Big = {.a = k, .b = 2, .c = 3, .d = 4, .e = 5, .f = 6, .g = 7, .h = 8, .i = 9};
	r.b = k + 1;
	return r;
}

pub fn f123_main () : i64
{
	var x : f123_Big = f123_make(1);
	var t : i64 = x.b;
	x = f123_make(5);
	return t * 10 + x.b;
}

struct f124_P { x : i64; y : i64; }

fn f124_touch (p : ptr f124_P) : i64 { return p.x; }

pub fn f124_main () : i64
{
	var p : f124_P = {.x = 3, .y = 4};
	var a : i64 = p.x + p.y;
	return a + f124_touch($p);
}


fn f245_f () : i64, i64, i64, i64, own ptr i64, own ptr i64, own ptr i64, own ptr i64, own ptr i64, own ptr i64 {
	var a : ptr i64 = malloc(8) as ptr i64;
	var b : ptr i64 = malloc(8) as ptr i64;
	var c : ptr i64 = malloc(8) as ptr i64;
	var d : ptr i64 = malloc(8) as ptr i64;
	var e : ptr i64 = malloc(8) as ptr i64;
	var g : ptr i64 = malloc(8) as ptr i64;
	@a = 1;
	@b = 2;
	@c = 3;
	@d = 4;
	@e = 5;
	@g = 6;
	return 0, 0, 0, 0, a, b, c, d, e, g;
}

pub fn f245_main () : i64 {
	var w : i64;
	var x : i64;
	var y : i64;
	var z : i64;
	var a : ptr i64;
	var b : ptr i64;
	var c : ptr i64;
	var d : ptr i64;
	var e : ptr i64;
	var g : ptr i64;
	w, x, y, z, a, b, c, d, e, g = f245_f();
	return w + x + y + z + @a + @b + @c + @d + @e + @g - 21;
}

var f347_hits : i64 = 0;
class f347_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f347_hits += self.x; } }
fn f347_sink (_v : i64) : void { }

fn f347_two () : f347_Caja, f347_Caja { return f347_Caja(3), f347_Caja(4); }
pub fn f347_main () : i64 { var a : f347_Caja, b : f347_Caja = f347_two(); f347_sink(a.x); f347_sink(b.x); return f347_hits; }

var f348_hits : i64 = 0;
class f348_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f348_hits += self.x; } }
fn f348_sink (_v : i64) : void { }

struct f348_S { p : ptr f348_Caja; }
fn f348_mk () : f348_S { return ({.p = new f348_Caja(6)} as f348_S); }
pub fn f348_main () : i64 { var s : f348_S = f348_mk(); f348_sink(s.p.x); return f348_hits; }

pub fn main() : i64 {
	if ((f118_main() & 255) != 78) { return 1; }
	if ((f119_main() & 255) != 90) { return 2; }
	if ((f120_main() & 255) != 33) { return 3; }
	if ((f121_main() & 255) != 144) { return 4; }
	if ((f122_main() & 255) != 45) { return 5; }
	if ((f123_main() & 255) != 26) { return 6; }
	if ((f124_main() & 255) != 10) { return 7; }
	if ((f245_main() & 255) != 0) { return 8; }
	if ((f347_main() & 255) != 7) { return 9; }
	if ((f348_main() & 255) != 6) { return 10; }
	return 0;
}
