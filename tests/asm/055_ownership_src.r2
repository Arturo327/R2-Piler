import "core";
from "core" import malloc, free;


pub fn f241_myfree (p : ptr i64) : void {
	free(p as ptr void);
}

pub fn f241_make_slot () : ptr own(f241_myfree) ptr i64 {
	var slot : ptr ptr i64 = malloc(8) as ptr ptr i64;
	var inner : ptr i64 = malloc(8) as ptr i64;
	@inner = 7;
	@slot = inner;
	return slot;
}

pub fn f241_main () : i64 {
	var s : ptr ptr i64 = f241_make_slot();
	if (@@s != 7) return 1;
	return 0;
}


pub fn f242_myfree (p : ptr i64) : void {
	free(p as ptr void);
}

pub fn f242_take2 (p : own(f242_myfree) ptr i64) : void {
	f242_myfree(p);
}

fn f242_drop_priv (p : consume ptr i64) : void {
	free(p as ptr void);
}

pub fn f242_read (p : borrow ptr i64) : i64 {
	return @p;
}

pub fn f242_read_own (p : own ptr i64) : i64 {
	return @p;
}

pub fn f242_main () : i64 {
	var a : ptr i64 = malloc(8) as ptr i64;
	var b : ptr i64 = malloc(8) as ptr i64;
	var c : ptr i64 = malloc(8) as ptr i64;
	@a = 5;
	@b = 6;
	@c = 7;
	var d : ptr i64 = malloc(8) as ptr i64;
	@d = 1;
	var r : i64 = f242_read(c) + f242_read_own(d);
	f242_take2(a);
	f242_drop_priv(b);
	return r - 8;
}

var f243_g : i64 = 0;

class f243_Persona {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f243_g += self.x; }
}

fn f243_make () : i64 {
	arr ps : f243_Persona[2] = {f243_Persona(1), f243_Persona(2)};
	return ps[0].x + ps[1].x;
}

pub fn f243_main () : i64 {
	var s : i64 = f243_make();
	return s + f243_g - 6;
}


var f244_g : i64 = 0;

pub class f244_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f244_g += self.x; }
}

pub fn f244_make () : ptr own f244_C {
	return new f244_C(5);
}

pub fn f244_main () : i64 {
	var p : ptr f244_C = f244_make();
	var r : i64 = p.x;
	return r + f244_g - 10;
}

var f260_seen : i64 = 0;
fn f260_add (v : i64) : void { f260_seen = f260_seen * 10 + v; }
fn f260_sink (_v : i64) : void { }

pub fn f260_rels (v : i32[]) : void { f260_add(v.len as i64); }

pub struct f260_P {
	x : i64;
	y : i64;
}
pub fn f260_relp (p : f260_P) : void { f260_add(p.x + p.y); }

arr f260_g : i32[2] = {7, 8};
arr f260_h : i32[1] = {9};

pub fn f260_makes () : own(f260_rels) i32[] {
	return f260_g;
}

pub fn f260_makep () : own(f260_relp) f260_P {
	return ({.x = 3, .y = 4} as f260_P);
}

pub fn f260_main () : i64 {
	var w : i32[] = f260_makes();
	var t : i64 = w[0] as i64;
	f260_sink(t);
	w = f260_h;
	if (f260_seen != 2) return 91;
	var q : f260_P = f260_makep();
	var u : i64 = q.x + q.y;
	f260_sink(u);
	q = ({.x = 0, .y = 0} as f260_P);
	f260_sink(q.x);
	return f260_seen + t + u - 41;
}

struct f266_SPN { p : ptr i64; n : i64; }
pub fn f266_main () : i64 {
	var s : f266_SPN = {.p = malloc(8) as ptr i64, .n = 3};
	@s.p = 7;
	return @s.p + s.n;
}

fn f267_id (p : ptr i64) : ptr i64 { return p; }
pub fn f267_main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 1;
	var q : ptr i64 = f267_id(p);
	return @q;
}

var f268_g : ptr i64;
fn f268_stash (p : ptr i64) : void { f268_g = p; }
pub fn f268_main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 2;
	f268_stash(p);
	return @f268_g;
}


fn f284_set(q : &ptr i64) : void { q = malloc(8) as ptr i64; @q = 42; }
fn f284_setpp(pp : ptr ptr i64) : void { @pp = new i64; @@pp = 7; }

pub fn f284_main() : i64 {
	var p : ptr i64 = NULL;
	f284_set(p);
	var a : i64 = @p;
	var q : ptr i64 = NULL;
	f284_setpp($q);
	return a + @q;
}


fn f285_fill(pp : ptr own ptr i64, n : borrow ptr u64) : i64 {
	@pp = new i64;
	@@pp = 34;
	@n = 1;
	return 3;
}

pub fn f285_main() : i64 {
	var line : ptr i64 = NULL;
	var n : u64 = 0;
	var r : i64 = f285_fill($line, $n);
	return r * 10 + @line;
}


fn f286_make(c : i64) : ptr i64 {
	if (c != 0) { var p : ptr i64 = malloc(8) as ptr i64; @p = 1; return p; }
	var q : ptr i64 = malloc(8) as ptr i64; @q = 2; return q;
}

pub fn f286_main() : i64 {
	var a : ptr i64 = f286_make(0);
	var b : ptr i64 = f286_make(1);
	return @a * 10 + @b;
}


fn f287_f() : i64 {
	var t : i64 = 0;
	var i : i64 = 0;
	while (i < 3) {
		var p : ptr i64 = new i64;
		@p = i;
		i += 1;
		if (i < 3) { continue; }
		t += @p;
	}
	return t;
}

pub fn f287_main() : i64 { return f287_f(); }


fn f288_f(c : i64) : i64 {
	var p : ptr i64 = NULL;
	var i : i64 = 0;
	while (i < 3) {
		p = new i64;
		@p = i;
		if (c != 0) { return @p; }
		i += 1;
	}
	return 9;
}

pub fn f288_main() : i64 { return f288_f(1) * 10 + f288_f(0); }

var f318_dc : i64 = 0;
class f318_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f318_dc += self.x; }
}
fn f318_make (flag : i64) : own(delete) ptr f318_C {
	if (flag == 0) { return NULL; }
	return new f318_C(6);
}
pub fn f318_main () : i64 {
	var _p : ptr f318_C = f318_make(0);
	var q : ptr f318_C = f318_make(1);
	if (q != NULL) { return f318_dc; }
	return 99;
}

fn f342_sink (_v : i64) : void { }
fn f342_make () : ptr own ptr i64, i64 {
	var pp : ptr ptr i64 = malloc(8) as ptr ptr i64;
	@pp = malloc(8) as ptr i64;
	@@pp = 9;
	return pp, 2;
}
pub fn f342_main () : i64 { var pp, n = f342_make(); var v : i64 = @@pp; f342_sink(v + n); return 0; }

var f349_hits : i64 = 0;
class f349_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f349_hits += self.x; } }
fn f349_sink (_v : i64) : void { }

fn f349_make () : ptr own ptr f349_Caja { var pp : ptr ptr f349_Caja = malloc(8) as ptr ptr f349_Caja; @pp = new f349_Caja(5); return pp; }
pub fn f349_main () : i64 { var pp = f349_make(); var e : ptr f349_Caja = @pp; f349_sink(e.x); return f349_hits; }


var f367_d : i64 = 0;

class f367_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f367_d += self.x; }
}

struct f367_S { p : ptr f367_Caja; }

fn f367_take (s : f367_S) : i64 {
	delete s.p;
	return 1;
}

pub fn f367_main () : i64 {
	var s : f367_S = {.p = new f367_Caja(5)};
	var r : i64 = f367_take(s);
	return f367_d + r;
}


var f368_d : i64 = 0;

class f368_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f368_d += self.x; }
}

struct f368_S { a : ptr f368_Caja; b : ptr f368_Caja; }

fn f368_take (s : f368_S) : i64 {
	delete s.b;
	return 1;
}

pub fn f368_main () : i64 {
	var s : f368_S = {.a = new f368_Caja(3), .b = new f368_Caja(4)};
	var r : i64 = f368_take(s);
	return f368_d + r;
}

pub fn main() : i64 {
	if ((f241_main() & 255) != 0) { return 1; }
	if ((f242_main() & 255) != 0) { return 2; }
	if ((f243_main() & 255) != 0) { return 3; }
	if ((f244_main() & 255) != 0) { return 4; }
	if ((f260_main() & 255) != 0) { return 5; }
	if ((f266_main() & 255) != 10) { return 6; }
	if ((f267_main() & 255) != 1) { return 7; }
	if ((f268_main() & 255) != 2) { return 8; }
	if ((f284_main() & 255) != 49) { return 9; }
	if ((f285_main() & 255) != 64) { return 10; }
	if ((f286_main() & 255) != 21) { return 11; }
	if ((f287_main() & 255) != 2) { return 12; }
	if ((f288_main() & 255) != 9) { return 13; }
	if ((f318_main() & 255) != 6) { return 14; }
	if ((f342_main() & 255) != 0) { return 15; }
	if ((f349_main() & 255) != 5) { return 16; }
	if ((f367_main() & 255) != 6) { return 17; }
	if ((f368_main() & 255) != 8) { return 18; }
	return 0;
}
