import "core";

var f321_dc : i64 = 0;
class f321_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f321_dc += self.x; }
}
var f321__g : ptr f321_C = new f321_C(5);
fn f321_sink (_v : i64) : void { }
pub fn f321_main () : i64 {
	f321_sink(1);
	return f321_dc;
}

var f322_dc : i64 = 0;
class f322_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f322_dc += self.x; }
}
var f322__g : ptr f322_C;
pub fn f322_main () : i64 {
	f322__g = new f322_C(3);
	f322__g = new f322_C(4);
	return f322_dc;
}

var f323_dc : i64 = 0;
class f323_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f323_dc += self.x; }
}
fn f323_get (v : i64) : i64 {
	static var p : ptr f323_C;
	p = new f323_C(v);
	return p.x;
}
pub fn f323_main () : i64 {
	var a : i64 = f323_get(3);
	var b : i64 = f323_get(4);
	return f323_dc + a * 0 + b * 0;
}

var f324_dc : i64 = 0;
class f324_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f324_dc += self.x; }
}
var f324_g : ptr f324_C = NULL;
pub fn f324_main () : i64 {
	var i : i64 = 0;
	while (i < 3) {
		f324_g = new f324_C(i + 1);
		i++;
	}
	var v : i64 = f324_g.x;
	return f324_dc + v * 0;
}

var f338_hits : i64 = 0;
class f338_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f338_hits += self.x; } }
struct f338_S { c : f338_Caja; }
var f338_g : f338_S = {.c = f338_Caja(5)};
pub fn f338_main () : i64 { return f338_g.c.x; }

var f339_hits : i64 = 0;
class f339_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f339_hits += self.x; } }
fn f339_sink (_v : i64) : void { }

var f339_g : ptr f339_Caja;
pub fn f339_main () : i64 {
	f339_g = new f339_Caja(3);
	var p : ptr f339_Caja = f339_g;
	f339_g = new f339_Caja(4);
	f339_sink(p.x);
	return p.x;
}


var f357_d : i64 = 0;

class f357_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f357_d += self.x; }
}

var f357_g : ptr f357_Caja;

pub fn f357_main () : i64 {
	f357_g = new f357_Caja(3);
	f357_g = NULL;
	f357_g = new f357_Caja(4);
	return f357_d;
}


var f358_d : i64 = 0;
var f358_c : i64 = 0;

class f358_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f358_d += self.x; }
}

var f358_g : ptr f358_Caja;

pub fn f358_main () : i64 {
	if (f358_c != 0) { f358_g = new f358_Caja(3); }
	return f358_d;
}


var f359_d : i64 = 0;

class f359_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f359_d += self.x; }
}

var f359_g1 : ptr f359_Caja;
var f359_g2 : ptr f359_Caja;

pub fn f359_main () : i64 {
	f359_g1 = new f359_Caja(3);
	f359_g2 = f359_g1;
	f359_g1 = NULL;
	return f359_g2.x;
}


var f369_d : i64 = 0;

class f369_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f369_d += self.x; }
}

var f369_g : ptr f369_Caja;

pub fn f369_main () : i64 {
	f369_g = new f369_Caja(3);
	delete f369_g;
	return f369_d;
}

var f375_d : i64 = 0;
var f375_gi : i64 = 0;
class f375_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f375_d += self.x; } }
type f375_PC = ptr f375_Caja;
fn f375_sink (_v : i64) : void { }
pub fn f375_main () : i64 {
	var s : f375_PC[] = new f375_PC[2];
	var i : i64 = f375_gi;
	s[i] = new f375_Caja(5);
	f375_sink(0);
	s[i] = new f375_Caja(7);
	return f375_d;
}

var f376_d : i64 = 0;
var f376_gi : i64 = 0;
class f376_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f376_d += self.x; } }
type f376_PC = ptr f376_Caja;
pub fn f376_main () : i64 {
	arr a : f376_PC[2];
	var i : i64 = f376_gi;
	a[i] = new f376_Caja(5);
	a[i] = new f376_Caja(7);
	return f376_d;
}

pub fn main() : i64 {
	if ((f321_main() & 255) != 0) { return 1; }
	if ((f322_main() & 255) != 3) { return 2; }
	if ((f323_main() & 255) != 3) { return 3; }
	if ((f324_main() & 255) != 3) { return 4; }
	if ((f338_main() & 255) != 5) { return 5; }
	if ((f339_main() & 255) != 3) { return 6; }
	if ((f357_main() & 255) != 3) { return 7; }
	if ((f358_main() & 255) != 0) { return 8; }
	if ((f359_main() & 255) != 3) { return 9; }
	if ((f369_main() & 255) != 3) { return 10; }
	if ((f375_main() & 255) != 5) { return 11; }
	if ((f376_main() & 255) != 5) { return 12; }
	return 0;
}
