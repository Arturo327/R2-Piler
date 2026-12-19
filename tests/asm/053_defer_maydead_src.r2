import "core";

var f325_hits : i64 = 0;
var f325_gv : i64 = 0;
class f325_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f325_hits += self.x; }
}
fn f325_sink (_v : i64) : void { }
pub fn f325_main () : i64 {
	var p : ptr f325_Caja = new f325_Caja(5);
	defer (p) f325_hits += 100;
	if (f325_gv > 0) {
		delete p;
	} else {
		f325_sink(p.x);
	}
	f325_sink(f325_gv);
	return f325_hits;
}


var f353_hits : i64 = 0;
var f353_gv : i64 = 1;

class f353_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f353_hits += self.x; }
}

fn f353_sink (_v : i64) : void { }

pub fn f353_main () : i64 {
	var p : ptr f353_Caja = new f353_Caja(5);
	defer (p) f353_hits += 100;
	if (f353_gv > 0) {
		delete p;
	} else {
		f353_sink(p.x);
	}
	f353_sink(f353_gv);
	return f353_hits;
}


var f354_seq : i64 = 0;

class f354_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f354_seq = f354_seq * 10 + self.x; }
}

pub fn f354_main () : i64 {
	var p : ptr f354_Caja = new f354_Caja(1);
	defer (p) f354_seq = f354_seq * 10 + 2;
	delete p;
	return f354_seq;
}

pub fn main() : i64 {
	if ((f325_main() & 255) != 105) { return 1; }
	if ((f353_main() & 255) != 105) { return 2; }
	if ((f354_main() & 255) != 21) { return 3; }
	return 0;
}
