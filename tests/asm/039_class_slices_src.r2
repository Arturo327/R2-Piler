import "core";
from "core" import malloc, free;


var f280_seen : i64 = 0;

class f280_P {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f280_seen += self.x > 0 ? 1 : 1; }
}

pub fn f280_main () : i64 {
	var s : f280_P[] = new f280_P[2];
	s[0] = f280_P(1);
	s[1] = f280_P(2);
	delete s;
	return f280_seen == 2 ? 0 : 9;
}


var f293_dc : i64 = 0;
class f293_C {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy () { f293_dc += 1; }
}

pub fn f293_main() : i64 {
	var s : f293_C[] = new f293_C[2];
	s[0] = f293_C(1);
	s[1] = f293_C(2);
	s = new f293_C[1];
	s[0] = f293_C(3);
	return f293_dc;
}

var f298_d : i64 = 0;
class f298_Caja {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { f298_d += self.x; }
}

pub fn f298_main() : i64 {
	var s : f298_Caja[] = new f298_Caja[2];
	s[0] = f298_Caja(3);
	s[1] = f298_Caja(4);
	var a : i64 = s[0].x + s[1].x;
	return f298_d + a * 0;
}

var f331_hits : i64 = 0;
type f331_PC = ptr f331_Caja;
class f331_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f331_hits += self.x; }
}
fn f331_del (s : f331_PC[]) : void { delete s[0]; }
pub fn f331_main () : i64 {
	var s : f331_PC[] = new f331_PC[1];
	s[0] = new f331_Caja(5);
	f331_del(s);
	return f331_hits;
}

var f332_hits : i64 = 0;
class f332_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f332_hits += self.x; }
}
fn f332_del (s : f332_Caja[]) : void { drop s[0]; }
pub fn f332_main () : i64 {
	var s : f332_Caja[] = new f332_Caja[1];
	s[0] = f332_Caja(5);
	f332_del(s);
	return f332_hits;
}

var f333_hits : i64 = 0;
var f333_gv : i64 = 1;
class f333_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f333_hits += self.x; }
}
fn f333_sink (_v : i64) : void { }
pub fn f333_main () : i64 {
	{
		arr a : f333_Caja[2] = {f333_Caja(1), f333_Caja(2)};
		a[f333_gv] = f333_Caja(3);
		a[0] = f333_Caja(4);
		f333_sink(a[0].x);
		f333_sink(a[1].x);
	}
	return f333_hits;
}

var f334_hits : i64 = 0;
class f334_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f334_hits += self.x; }
}
fn f334_sink (_v : i64) : void { }
pub fn f334_main () : i64 {
	var i : i64 = 0;
	var c : f334_Caja = f334_Caja(1);
	while (i < 3) {
		var c2 : f334_Caja = c;
		f334_sink(c2.x);
		i++;
	}
	f334_sink(c.x);
	return f334_hits;
}

var f336_hits : i64 = 0;
class f336_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f336_hits += self.x; } }
fn f336_sink (_v : i64) : void { }

type f336_PC = ptr f336_Caja;
fn f336_gx (p : ptr f336_Caja) : i64 { return p.x; }
pub fn f336_main () : i64 {
	var s : f336_PC[] = new f336_PC[2];
	s[0] = new f336_Caja(5);
	s[1] = new f336_Caja(7);
	f336_sink(f336_gx(s[0]));
	f336_sink(f336_gx(s[1]));
	return f336_hits;
}

var f341_hits : i64 = 0;
class f341_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f341_hits += self.x; } }

type f341_PC = ptr f341_Caja;
fn f341_del (s : f341_PC[]) : void { delete s[0]; }
fn f341_make () : f341_PC[] { var s : f341_PC[] = new f341_PC[1]; s[0] = new f341_Caja(5); return s; }
pub fn f341_main () : i64 { var s : f341_PC[] = f341_make(); f341_del(s); delete s; return f341_hits; }

var f344_hits : i64 = 0;
class f344_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f344_hits += self.x; } }
fn f344_sink (_v : i64) : void { }

pub fn f344_main () : i64 { var s : f344_Caja[] = new f344_Caja[2]; s[0] = f344_Caja(1); s[1] = f344_Caja(2); s[0] = f344_Caja(4); f344_sink(s[0].x); f344_sink(s[1].x); return f344_hits; }

var f352_hits : i64 = 0;
class f352_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f352_hits += self.x; } }
fn f352_sink (_v : i64) : void { }

pub fn f352_main () : i64 { var i : i64 = 0; var c : f352_Caja = f352_Caja(1); while (i < 3) { var c2 : f352_Caja = c; f352_sink(c2.x); c = f352_Caja(2); f352_sink(c.x); i++; } return f352_hits; }

var f371_d : i64 = 0;
class f371_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f371_d += self.x; } }
type f371_PC = ptr f371_Caja;
fn f371_passthru (s : f371_PC[]) : f371_PC[] { return s; }
pub fn f371_main () : i64 {
	var s : f371_PC[] = new f371_PC[2];
	s[0] = new f371_Caja(5);
	s[1] = new f371_Caja(7);
	var t : f371_PC[] = f371_passthru(s);
	var e0 : f371_PC = t[0];
	var e1 : f371_PC = t[1];
	return f371_d + e0.x + e1.x;
}

var f372_d : i64 = 0;
class f372_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f372_d += self.x; } }
type f372_PC = ptr f372_Caja;
fn f372_passthru (s : f372_PC[]) : f372_PC[] { return s; }
pub fn f372_main () : i64 {
	var s : f372_PC[] = new f372_PC[2];
	s[0] = new f372_Caja(5);
	s[1] = new f372_Caja(7);
	var t : f372_PC[] = f372_passthru(s);
	delete t[0];
	delete t[1];
	return f372_d;
}

var f373_d : i64 = 0;
class f373_Caja { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { f373_d += self.x; } }
type f373_PC = ptr f373_Caja;
pub fn f373_main () : i64 {
	var s : f373_PC[] = new f373_PC[2];
	s[0] = new f373_Caja(5);
	s[1] = new f373_Caja(7);
	var t : f373_PC[] = s;
	var a : f373_PC = t[0];
	var b : f373_PC = t[1];
	return f373_d + a.x + b.x;
}

pub fn main() : i64 {
	if ((f280_main() & 255) != 0) { return 1; }
	if ((f293_main() & 255) != 3) { return 2; }
	if ((f298_main() & 255) != 7) { return 3; }
	if ((f331_main() & 255) != 5) { return 4; }
	if ((f332_main() & 255) != 5) { return 5; }
	if ((f333_main() & 255) != 8) { return 6; }
	if ((f334_main() & 255) != 1) { return 7; }
	if ((f336_main() & 255) != 12) { return 8; }
	if ((f341_main() & 255) != 5) { return 9; }
	if ((f344_main() & 255) != 7) { return 10; }
	if ((f352_main() & 255) != 7) { return 11; }
	if ((f371_main() & 255) != 12) { return 12; }
	if ((f372_main() & 255) != 12) { return 13; }
	if ((f373_main() & 255) != 12) { return 14; }
	return 0;
}
