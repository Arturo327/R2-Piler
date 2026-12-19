import "core";


var f252_seen : i64 = 0;
fn f252_sink (_p : ptr i64) : void { }

pub fn f252_make (v : i64) : ptr i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = v;
	defer (p) {
		f252_seen = f252_seen * 10 + @p;
		core::free(p);
	}
	return p;
}

pub fn f252_main () : i64 {
	var q : ptr i64 = f252_make(7);
	var v : i64 = @q;
	if (f252_seen != 0) return 90;
	var v2 : i64 = @q;
	q = NULL;
	f252_sink(q);
	return f252_seen * 10 + v + v2 - 84;
}


fn f253_sink (_p : ptr i64) : void { }

pub fn f253_make (v : i64) : ptr i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = v;
	defer (p) core::free(p);
	return p;
}

pub fn f253_main () : i64 {
	var q : ptr i64 = f253_make(7);
	var v : i64 = @q;
	q = NULL;
	f253_sink(q);
	return v - 7;
}


var f254_seen : i64 = 0;
fn f254_sink (_p : ptr i64) : void { }

fn f254_consume_it (p : ptr i64) : void {
	defer (p) {
		f254_seen = @p;
		core::free(p);
	}
}

pub fn f254_main () : i64 {
	var p : ptr i64 = core::malloc(8) as ptr i64;
	@p = 42;
	f254_consume_it(p);
	p = NULL;
	f254_sink(p);
	return f254_seen - 42;
}

var f259_seen : i64 = 0;
fn f259_add (v : i64) : void { f259_seen = f259_seen * 10 + v; }
fn f259_sink (_v : i64) : void { }

arr f259_g : i32[2] = {7, 8};
arr f259_h : i32[1] = {9};

pub fn f259_makes () : i32[] {
	var v : i32[] = f259_g;
	defer (v) f259_add((v.len + v[0]) as i64);
	return v;
}

pub struct f259_P {
	x : i64;
	y : i64;
}

pub fn f259_makep () : f259_P {
	var p : f259_P = {.x = 3, .y = 4};
	defer (p) f259_add(p.x + p.y);
	return p;
}

pub fn f259_main () : i64 {
	var w : i32[] = f259_makes();
	if (f259_seen != 0) return 90;
	var t : i64 = w[0] as i64;
	f259_sink(t);
	w = f259_h;
	if (f259_seen != 9) return 91;
	var q : f259_P = f259_makep();
	if (f259_seen != 9) return 92;
	var u : i64 = q.x + q.y;
	f259_sink(u);
	q = ({.x = 0, .y = 0} as f259_P);
	f259_sink(q.x);
	return f259_seen + t + u - 111;
}

pub fn main() : i64 {
	if ((f252_main() & 255) != 0) { return 1; }
	if ((f253_main() & 255) != 0) { return 2; }
	if ((f254_main() & 255) != 0) { return 3; }
	if ((f259_main() & 255) != 0) { return 4; }
	return 0;
}
