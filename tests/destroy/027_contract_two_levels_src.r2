from "core" import malloc, free;

fn both (p : borrow ptr borrow ptr i64) : void { free(@p as ptr void); }

fn both2 (p : borrow ptr borrow ptr i64) : void { free(p as ptr void); }

pub fn main () : i64 {
	var a : ptr i64 = malloc(8) as ptr i64;
	var pp : ptr ptr i64 = $a;
	both(pp);
	var b : ptr i64 = malloc(8) as ptr i64;
	var qq : ptr ptr i64 = $b;
	both2(qq);
	return 0;
}
