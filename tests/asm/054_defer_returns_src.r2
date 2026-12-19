var f302_d : i64 = 0;
class f302_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f302_d += self.x; }
}

pub fn f302_get() : i64 {
	var c : f302_Caja = f302_Caja(5);
	defer (c) f302_d += 10;
	return c.x;
}
pub fn f302_main() : i64 {
	var v : i64 = f302_get();
	return f302_d + v;
}

var f303_d : i64 = 0;
class f303_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f303_d += self.x; }
}

fn f303_use(p : ptr f303_Caja) : i64 {
	defer (p) f303_d += 10;
	return p.x;
}
pub fn f303_main() : i64 {
	var c : f303_Caja = f303_Caja(5);
	var a : i64 = f303_use($c);
	return f303_d + a;
}

import "core";
var f304_d : i64 = 0;
class f304_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f304_d += self.x; }
}
fn f304_make() : ptr f304_Caja {
	var p : ptr f304_Caja = new f304_Caja(5);
	// returned: the synthetic runs the defer body first, then the
	// automatic destroy+free, at the caller.
	defer (p) f304_d += 10;
	return p;
}
pub fn f304_main() : i64 {
	var p : ptr f304_Caja = f304_make();
	var a : i64 = p.x;
	return f304_d + a;
}


var f364_d : i64 = 0;

class f364_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f364_d += self.x; }
}

fn f364_passthru (p : ptr f364_Caja) : ptr f364_Caja {
	defer (p) f364_d += 10;
	return p;
}

pub fn f364_main () : i64 {
	var p : ptr f364_Caja = new f364_Caja(5);
	var q : ptr f364_Caja = f364_passthru(p);
	delete q;
	return f364_d;
}


var f365_d : i64 = 0;

class f365_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f365_d += self.x; }
}

fn f365_passthru (p : ptr f365_Caja) : ptr f365_Caja {
	defer (p) f365_d += 10;
	return p;
}

pub fn f365_main () : i64 {
	var p : ptr f365_Caja = new f365_Caja(5);
	var q : ptr f365_Caja = f365_passthru(p);
	var v : i64 = q.x;
	return f365_d + v;
}


var f366_d : i64 = 0;

class f366_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f366_d += self.x; }
}

fn f366_passthru (p : ptr f366_Caja) : ptr f366_Caja {
	defer (p) f366_d += 10;
	return p;
}

pub fn f366_main () : i64 {
	var q : ptr f366_Caja = f366_passthru(new f366_Caja(5));
	return f366_d;
}

pub fn main() : i64 {
	if ((f302_main() & 255) != 20) { return 1; }
	if ((f303_main() & 255) != 20) { return 2; }
	if ((f304_main() & 255) != 20) { return 3; }
	if ((f364_main() & 255) != 15) { return 4; }
	if ((f365_main() & 255) != 20) { return 5; }
	if ((f366_main() & 255) != 15) { return 6; }
	return 0;
}
