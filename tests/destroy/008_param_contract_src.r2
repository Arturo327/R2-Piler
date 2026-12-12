from "stdlib" import malloc, free;

pub fn bad(p : borrow ptr i64) : void {
	free(p as ptr void);
}

pub fn ok(_p : borrow ptr i64) : void {
	free(_p as ptr void);
}

pub fn take(p : consume ptr i64) : void {
	free(p as ptr void);
}

pub fn leak(p : consume ptr i64) : void {
}

pub fn main() : i64 {
	var a : ptr i64 = malloc(8) as ptr i64;
	bad(a);
	var b : ptr i64 = malloc(8) as ptr i64;
	ok(b);
	var c : ptr i64 = malloc(8) as ptr i64;
	take(c);
	var d : ptr i64 = malloc(8) as ptr i64;
	leak(d);
	return 0;
}
