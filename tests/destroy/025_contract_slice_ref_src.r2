from "core" import malloc, free;

var hits : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}

type PC = ptr Caja;

fn badborrow (s : borrow PC[]) : void { delete s[0]; }

fn okconsume (s : consume PC[]) : void { delete s[0]; }

fn badconsume (s : consume PC[]) : void { }

fn relborrow (p : &borrow ptr i64) : void { free(p as ptr void); }

fn leakconsume (p : &consume ptr i64) : void { }

fn okconsume2 (p : &consume ptr i64) : void { free(p as ptr void); }

pub fn main () : i64 {
	var a : PC[] = new PC[1];
	a[0] = new Caja(1);
	badborrow(a);
	var b : PC[] = new PC[1];
	b[0] = new Caja(2);
	okconsume(b);
	var c : PC[] = new PC[1];
	c[0] = new Caja(3);
	badconsume(c);
	var x : ptr i64 = malloc(8) as ptr i64;
	relborrow(x);
	var y : ptr i64 = malloc(8) as ptr i64;
	leakconsume(y);
	var z : ptr i64 = malloc(8) as ptr i64;
	okconsume2(z);
	return hits;
}
