import "core";
from "core" import malloc, free;

var f320_freed : i64 = 0;
fn f320_rel (q : ptr i8) : void { f320_freed += 1; free(q); }
fn f320_borrowfn (_q : ptr i8) : void { f320_freed += 100; }
pub fn f320_main () : i64 {
	var cb : ptr fn (q : ptr i8) : void = f320_rel;
	var slot : ptr (ptr fn (q : ptr i8) : void) = $cb;
	@slot = f320_borrowfn;
	var p : ptr i8 = malloc(4);
	cb(p);
	return f320_freed;
}

var f328_hits : i64 = 0;
var f328_gv : i64 = 1;
class f328_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f328_hits += self.x; }
}
fn f328_make1 () : ptr f328_Caja { return new f328_Caja(5); }
fn f328_make2 () : ptr f328_Caja { return new f328_Caja(7); }
fn f328_sink (_v : i64) : void { }
pub fn f328_main () : i64 {
	var fp : ptr fn() : ptr f328_Caja = f328_gv > 0 ? f328_make1 : f328_make2;
	var p : ptr f328_Caja = fp();
	f328_sink(p.x);
	return f328_hits;
}

var f329_hits : i64 = 0;
class f329_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f329_hits += self.x; }
}
fn f329_sinkall (rest : ...consume ptr f329_Caja) : void {
	var i : i64 = 0;
	while (i < rest.len) {
		delete rest[i];
		i++;
	}
}
pub fn f329_main () : i64 {
	f329_sinkall(new f329_Caja(5), new f329_Caja(7));
	return f329_hits;
}

var f330_hits : i64 = 0;
class f330_Caja {
	x : i64;
	init (self, v : i64) { self.x = v; }
	destroy (self) { f330_hits += self.x; }
}
fn f330_sinkall (rest : ...ptr f330_Caja) : void {
	var i : i64 = 0;
	while (i < rest.len) {
		delete rest[i];
		i++;
	}
}
pub fn f330_main () : i64 {
	f330_sinkall(new f330_Caja(5), new f330_Caja(7));
	return f330_hits;
}

var f340_hits : i64 = 0;
var f340_gv : i64 = 1;
fn f340_rel1 (pp : ptr consume ptr i64) : void { free(@pp as ptr void); f340_hits += 1; }
fn f340_rel2 (pp : ptr consume ptr i64) : void { free(@pp as ptr void); f340_hits += 10; }
pub fn f340_main () : i64 {
	var fp : ptr fn (pp : ptr ptr i64) : void = f340_gv > 0 ? f340_rel1 : f340_rel2;
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 7;
	fp($p);
	p = NULL;
	return f340_hits;
}

pub fn main() : i64 {
	if ((f320_main() & 255) != 100) { return 1; }
	if ((f328_main() & 255) != 5) { return 2; }
	if ((f329_main() & 255) != 12) { return 3; }
	if ((f330_main() & 255) != 12) { return 4; }
	if ((f340_main() & 255) != 1) { return 5; }
	return 0;
}
