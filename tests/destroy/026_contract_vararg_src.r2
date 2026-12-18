import "core";

var hits : i64 = 0;

class Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { hits += self.x; }
}

fn leakconsume (rest : ...consume ptr Caja) : void { }

fn okconsume (rest : ...consume ptr Caja) : void {
	var i : i64 = 0;
	while (i < rest.len) {
		delete rest[i];
		i++;
	}
}

fn badborrow (rest : ...borrow ptr Caja) : void {
	var i : i64 = 0;
	while (i < rest.len) {
		delete rest[i];
		i++;
	}
}

pub fn main () : i64 {
	var a : ptr Caja = new Caja(1);
	leakconsume(a);
	var b : ptr Caja = new Caja(2);
	okconsume(b);
	var c : ptr Caja = new Caja(3);
	badborrow(c);
	return hits;
}
